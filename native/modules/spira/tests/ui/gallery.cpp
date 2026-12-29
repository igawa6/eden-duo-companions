// Synthetic values for checking the interface without a game or a handheld.
#include "ui/view.h"
#include "profile_sample.h"
#include <fstream>
#include <string>
#include <iostream>
#include <chrono>
using namespace spira;
using namespace spira::ui;

int main(int argc,char** argv){
    if(argc<2)return 2;
    View view;
    const std::string dir=argv[1];
    std::vector<double> elapsed;
    auto render=[&](const std::string& name,const Journal& j){
        auto t=std::chrono::steady_clock::now();
        const auto& result=view.paint(j);
        elapsed.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count());
        std::ofstream f(dir+"/"+name+".rgba",std::ios::binary);
        f.write(reinterpret_cast<const char*>(result.pixels.data()),W*H*4);
        if(!f) std::exit(3);
    };
    Journal j;
    render("launcher",j);
    for(auto game:{Game::X,Game::X2}){
        Journal waiting;
        waiting.set_program(game);
        waiting.act("tab",0);
        render(game==Game::X?"waiting":"waiting-x2",waiting);
    }
    Frame x;
    x.game=Game::X;x.mode=Mode::Battle;x.play_seconds=3930;x.gil=146820;x.primers=0x211;
    x.party[0]={"Tidus",nullptr,499,520,10,12,83,true};
    x.party[1]={"Yuna",nullptr,481,512,67,84,38,true};
    x.party[2]={"Auron",nullptr,156,1030,15,33,100,true};
    x.count=3;
    x.party[0].growth=demo::example(0);
    j.observe(x);
    x.party[0].hp=395;x.party[1].hp=512;x.party[1].mp=53;
    j.observe(x);
    render("party",j);
    {
        auto sample=x;
        sample.count=6;
        sample.party[0].hp=99999;
        sample.party[0].max_hp=99999;
        sample.party[1].hp=0;
        sample.party[2].status="Defend";
        sample.party[3]={"Kimahri",nullptr,4520,6700,70,95,46,false};
        sample.party[4]={"Lulu",nullptr,512,512,0,999,0,false};
        sample.party[5]={"Wakka",nullptr,0,480,25,25,99,false};
        auto panel=j;
        panel.observe(sample);
        sample.party[0].hp=1;
        panel.observe(sample);
        render("critical",panel);
        sample.mode=Mode::Field;
        panel.observe(sample);
        panel.act("turn",1);
        render("reserves",panel);
    }
    x.count=2;x.mode=Mode::Field;x.party[1]=x.party[2];
    j.observe(x);
    render("two",j);
    {
        auto solo=j;
        solo.frame.count=1;
        render("solo",solo);
    }
    auto speak=[&](const char* name,const char* words){
        std::snprintf(x.line.speaker,sizeof(x.line.speaker),"%s",name);
        std::snprintf(x.line.text,sizeof(x.line.text),"%s",words);
        j.observe(x);
    };
    speak("Scout","The tide is falling. There's a path through the reef now.");
    speak("Navigator","Do the lights on the eastern shore still work?");
    speak("Scout","One of them does.");
    speak("Navigator","Good. Keep it on your left until the water changes color. We'll meet you by the old harbor.");
    render("dialogue",j);
    j.act("history",4);j.act("history",6);j.act("history",3);
    render("saved",j);j.act("history",3);
    j.act("history",-1);render("earlier",j);
    j.act("tab",2);j.flags[0][4]=3;j.flags[0][2]=0xf;
    render("collections",j);
    j.act("group",1);j.act("note",2);
    render("primer",j);
    j.act("reveal",1);render("preview-item",j);
    j.act("reveal",1);render("hint",j);
    j.act("tab",2);j.act("group",0);j.flags[0][0]=7;j.act("note",3);
    render("journey",j);
    Frame b;
    b.game=Game::X2;b.mode=Mode::Battle;b.chapter=3;b.gil=58720;b.play_seconds=12937;b.progress_percent=42;b.count=3;
    b.party[0]={"Yuna","Songstress",643,850,86,96,-1,true};
    b.party[1]={"Rikku","Thief",522,720,37,52,-1,true};
    b.party[2]={"Paine","Warrior",950,950,35,42,-1,true};
    for(int i=0;i<3;i++)b.party[i].level=16+i;
    j.observe(b);j.act("tab",0);
    b.party[1].hp=403;b.party[0].mp=64;
    j.observe(b);
    render("x2",j);
    b.mode=Mode::Field;
    j.observe(b);
    render("x2-field",j);
    j.act("tab",2);
    render("guide2",j);j.act("group",1);j.act("turn",1);
    render("dress",j);
    // The two maps use invented travel sequences, with the same two-sample
    // confirmation as the running companion. Earlier visits start covered.
    for(bool sequel:{false,true}){
        Journal panel;
        auto f=sequel?b:x;
        f.line={};f.story=365;f.play_seconds=120;
        auto travel=[&](int room){
            f.location=room;++f.play_seconds;panel.observe(f);panel.observe(f);
        };
        std::string which=sequel?"x2-":"x-";
        if(sequel)travel(311);else travel(368);
        panel.act("tab",int(Tab::Map));
        render(which+"local-first",panel);
        if(sequel){
            for(int room:{184,185,186,187,160,161,156,166,167})travel(room);
        }else{
            for(int room:{376,371,389,48,49,50,63,19,20,22,21,67,69,17,60,42,17,144})travel(room);
        }
        render(which+"local",panel);
        if(sequel){travel(182);travel(193);travel(182);}
        panel.act("chart",0);
        render(which+"world",panel);
        panel.act("chart",2);
        f.play_seconds=11;travel(sequel?311:368);
        panel.act("chart",3);
        render(which+"past",panel);
        panel.act("chart",6);

        panel.act("tab",int(Tab::Loadout));
        auto& bag=f.loadout;
        bag.item_count=8;bag.items_known=true;bag.gear_known=true;
        for(int i=0;i<8;++i)bag.items[i]={uint16_t(0x2000+i),uint8_t(32-4*i)};
        if(!sequel){
            f.count=3;
            f.party[2]={b.party[0].name,nullptr,391,490,45,63,54,false};
        }
        bag.wearers=7;
        bag.gear_count=16;
        for(int i=0;i<bag.gear_count;++i){
            auto& g=bag.gear[i];
            g.slot=uint8_t(i);g.quantity=1;
            if(i<6)g.wearer=int8_t(i/2);
            if(sequel){
                g.kind=loadout::Kind::Accessory;
                g.id=uint16_t(0x9000+i);
                if(i<6)g.slot=uint8_t(i%2);
                else g.quantity=uint8_t(1+i%3);
            }else{
                constexpr uint8_t id[]={0,2,1};
                constexpr uint16_t inventory[]={0x5001,0x5010,0x5021,0x503a,0x503e,
                                                 0x5051,0x5060,0x5078,0x501c,0x5090};
                const bool armor=i<6?i%2:(i>=11&&i!=14);
                g.owner=int8_t(i<6?i/2:i<14?0:i-13);
                g.character=id[g.owner];
                g.kind=armor?loadout::Kind::Armor:loadout::Kind::Weapon;
                g.id=i>=6?inventory[i-6]:armor?0x509d:i==2?0x5045:0x5046;
                g.slots=uint8_t(4-i%3);
                g.abilities[0]=uint16_t(armor?0x8072:0x8062+i%3);
                g.abilities[1]=uint16_t(armor?0x8055:0x801e + 4*(i%4));
            }
        }
        panel.observe(f);panel.act("gear_row",2);
        auto home=panel;
        home.act("tab",5);
        render(which+"home",home);
        home.act("tab",2);home.act("group",2);home.act("goal",0);
        render(which+"pinned",home);
        home.act("tab",5);render(which+"goal",home);
        render(which+"items",panel);
        auto status=panel;
        status.act("tab",0);status.act("member",0);
        render(which+"status",status);
        if(!sequel){
            status.act("profile",1);
            render(which+"growth",status);
            status.act("profile",2);
            render(which+"modes",status);
        }
        panel.act("loadout",1);
        render(which+"gear",panel);
        panel.loadout.pick(panel,(int64_t(670)<<32)|194);
        render(which+"compare",panel);
        f.mode=Mode::Battle;
        panel.observe(f);
        for(int sec=0;sec<18;++sec){
            ++f.play_seconds;
            if(sec==5){f.party[0].hp-=65;f.party[1].mp-=4;}
            if(sec==12){f.party[0].hp+=32;f.party[1].hp-=87;}
            panel.observe(f);
        }
        panel.act("loadout",2);
        render(which+"report",panel);
        f.mode=Mode::Field;panel.observe(f);
        f.mode=Mode::Battle;panel.observe(f);
        panel.act("fight",1);
        render(which+"latest",panel);
        ++f.play_seconds;f.party[0].hp-=10;panel.observe(f);
        f.mode=Mode::Field;panel.observe(f);
        panel.act("recall",1);
        render(which+"archive",panel);
    }
    std::sort(elapsed.begin(),elapsed.end());
    std::cout<<"Median redraw "<<elapsed[elapsed.size()/2]<<" ms on this host\n";
}
