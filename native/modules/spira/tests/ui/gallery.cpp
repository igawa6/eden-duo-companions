// Synthetic values for checking the interface without a game or a handheld.
#include "ui/view.h"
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
    render("waiting",j);
    Frame x;
    x.game=Game::X;x.mode=Mode::Battle;x.play_seconds=3930;x.gil=146820;x.primers=0x211;
    x.party[0]={"Tidus",nullptr,499,520,10,12,83,true};
    x.party[1]={"Yuna",nullptr,481,512,67,84,38,true};
    x.party[2]={"Auron",nullptr,156,1030,15,33,100,true};
    x.count=3;
    j.observe(x);
    x.party[0].hp=395;x.party[1].hp=512;x.party[1].mp=53;
    j.observe(x);
    render("party",j);
    x.count=2;x.mode=Mode::Field;x.party[1]=x.party[2];
    j.observe(x);
    render("two",j);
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
    j.act("history",-1);render("earlier",j);
    j.act("tab",2);j.flags[0][4]=3;j.flags[0][2]=0xf;
    render("collections",j);
    j.act("group",1);j.act("note",2);
    render("primer",j);
    j.act("reveal",1);render("preview-item",j);
    j.act("reveal",1);render("hint",j);
    j.act("tab",1);j.flags[0][0]=7;j.act("note",3);
    render("journey",j);
    Frame b;
    b.game=Game::X2;b.mode=Mode::Battle;b.chapter=3;b.gil=58720;b.play_seconds=12937;b.progress_percent=42;b.count=3;
    b.party[0]={"Yuna","Songstress",643,850,86,96,-1,true};
    b.party[1]={"Rikku","Thief",522,720,37,52,-1,true};
    b.party[2]={"Paine","Warrior",950,950,35,42,-1,true};
    j.observe(b);j.act("tab",0);
    b.party[1].hp=403;b.party[0].mp=64;
    j.observe(b);
    render("x2",j);j.act("tab",2);
    render("guide2",j);j.act("group",1);j.act("turn",1);
    render("dress",j);
    std::sort(elapsed.begin(),elapsed.end());
    std::cout<<"Median redraw "<<elapsed[elapsed.size()/2]<<" ms on this host\n";
}
