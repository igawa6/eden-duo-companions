#include "dsmod_module_extensions.h"
#include "ui/journal.h"
#include <cassert>
#include <iostream>
#include <map>
#include <memory>
#include <string>

using namespace spira;
using namespace spira::ui;

static void story_safety() {
    int checked=0;
    for(int game:{0,1}) {
        Journal j;
        assert(!j.act("group",1));
        assert(j.act("game",game));
        for(int g=0;g<tracker::groups(game);g++) {
            assert(j.act("tab",int(Tab::Journal)));
            assert(j.act("group",g));
            const auto& section=tracker::group(game,g);
            assert(!j.show_hint()&&!j.list_open);
            for(int i=0;i<section.size;i++) {
                if(i&&i%rows==0)assert(j.act("turn",1));
                assert(j.act("note",i%rows));
                assert(j.selected()==i&&!j.known(g,i));
                j.flags[game][g]|=uint64_t(1)<<i;
                assert(!j.show_hint()&&!j.known(g,i));
                assert(std::strcmp(j.item_name(i),section.items[i].name));
                assert(j.act("reveal",1)&&j.known(g,i)&&!j.show_hint());
                assert(!std::strcmp(j.item_name(i),section.items[i].name));
                assert(j.act("reveal",1)&&j.show_hint());
                assert(j.act("reveal",1)&&!j.show_hint());
                assert(j.act("note",i%rows)&&!j.known(g,i));
                assert(j.act("reveal",0)&&j.known(g,i)&&!j.show_hint());
                assert(j.act("reveal",0)&&!j.known(g,i));
                auto label=section.items[i].name;
                assert(Canvas::width(strong29,label)<700);
                assert(Canvas::width(strong26,section.name)<(g?320:401));
                ++checked;
            }
            assert(j.done(g)==section.size);
            if(section.size%rows)assert(!j.act("note",section.size%rows));
            assert(j.act("reveal",0));
        }
        assert(j.act("tab",0)&&!j.list_open);
        assert(!j.act("reveal",0)&&!j.act("note",1)&&!j.act("group",1));
        Frame f;
        f.game=game?Game::X2:Game::X;
        f.count=3;
        f.dresspheres=5;f.primers=5;j.observe(f);
        f.story=1321;f.chapter=3;j.observe(f);
        assert(j.act("tab",2)&&j.act("group",0)&&j.automatic(0));
        assert(!j.known(0,0)&&!j.show_hint());
        assert(j.act("tab",2)&&j.act("group",1));
        while(j.offset())assert(j.act("turn",-1));
        assert(j.act("note",0));
        assert(j.known(1,0)&&!j.known(1,1)&&j.known(1,2));
        assert(!j.show_hint());
        assert(j.act("reveal",1)&&j.show_hint());
        f.dresspheres=f.primers=0;j.observe(f);
        assert(!j.known(1,0)&&!j.show_hint()&&!j.hint_open);
        assert(j.act("reveal",1)&&j.known(1,0)&&!j.show_hint());
        assert(j.act("game",1-game)&&j.group()<0&&!j.show_hint());
        assert(!j.automatic(1));
        assert(j.act("tab",0)&&j.active()&&j.pages()==1);
        f.count=8;j.observe(f);assert(j.pages()==3);
        j.act("turn",-1);assert(j.offset()==2);f.count=2;j.observe(f);
        assert(j.offset()==0);
    }
    assert(checked==250);
}

static void collection(){
    Journal j;
    assert(j.launcher()&&!j.active());
    for(auto game:{Game::X,Game::X2}){
        const bool sequel=game==Game::X2;
        // Browsing notes must never launch a game or mark any room visited.
        assert(j.act("browse",!sequel)&&j.tab==Tab::Home&&j.x2!=sequel);
        assert(j.act("hub",4)&&j.group()==0);
        assert(j.act("tab",5)&&!j.launcher()&&j.x2!=sequel);
        assert(j.act("tab",2));
        j.set_program(game);
        assert(!j.launcher()&&!j.active()&&j.x2==sequel&&!j.chart().live());
        assert(j.tab==Tab::Home&&!j.act("browse",0));
        assert(j.act("hub",5)&&j.group()==1);
        j.set_program(game);
        assert(j.group()==1);
        assert(j.act("tab",0));
        assert(j.act("shortcut",0)&&j.group()==0);
        assert(j.act("tab",int(Tab::Party)));
        assert(j.act("shortcut",1)&&j.tab==Tab::Journal&&j.group()<0);
        assert(j.act("tab",int(Tab::Party)));
        Frame f;
        f.game=game;f.mode=Mode::Field;f.count=1;f.location=sequel?311:368;
        j.observe(f);
        assert(j.active()&&!j.chart().live());
        j.observe(f);
        assert(j.act("tab",5)&&j.act("hub",1)&&j.profile.open());
        assert(j.act("tab",5)&&j.act("hub",6)&&j.loadout.section==2);
        assert(j.act("tab",5)&&j.act("hub",7)&&j.book().saved_only);
        assert(j.act("tab",5)&&j.act("hub",0)&&j.chart().raw_room()==f.location);
        assert(j.act("tab",int(Tab::Party)));
        j.observe({});
        assert(!j.launcher()&&!j.active()); // The program still owns the title screen.
        j.set_program(Game::Unknown);
        assert(j.launcher()&&!j.active()&&!j.chart().live());
        assert(j.charts[sequel].saved.count()==1&&!j.charts[sequel].live());
    }
}

static void battle_changes(){
    for(auto game:{Game::X,Game::X2}){
        Journal j;
        Frame f;
        f.game=game;f.play_seconds=304;f.count=2;
        f.party[0]={"One",nullptr,99,104,7,9,-1,true};
        f.party[1]={"Two",nullptr,80,80,10,11,-1,true};
        j.observe(f);
        f.mode=Mode::Battle;f.party[0].hp=76;
        j.observe(f);
        assert(!j.recent[0].hp.amount);
        f.party[0].hp=19;f.party[0].mp=6;f.party[1].mp=11;
        j.observe(f);
        assert(j.recent[0].hp.amount==-57&&j.recent[0].mp.amount==-1&&j.recent[1].mp.amount==1);
        for(int i=0;i<12;i++)j.observe(f);
        assert(j.recent[0].hp.amount==-57);
        j.observe(f);
        assert(!j.recent[0].hp.amount);
        f.party[0].hp=99;j.observe(f);assert(j.recent[0].hp.amount==80);
        std::swap(f.party[0],f.party[1]);j.observe(f);
        assert(!j.recent[0].hp.amount&&!j.recent[1].hp.amount);
        f.party[0].max_hp=100;f.party[0].hp=90;j.observe(f);
        assert(!j.recent[0].hp.amount);
        f.party[0].hp=0;j.observe(f);assert(j.recent[0].hp.amount==-90);
        f.mode=Mode::Field;j.observe(f);assert(!j.recent[0].hp.amount);
        f.mode=Mode::Battle;j.observe(f);f.party[0].hp=96;f.play_seconds=3;j.observe(f);
        assert(!j.recent[0].hp.amount);
        f.party[0].hp=55;j.observe(f,true);assert(!j.recent[0].hp.amount);
        f.party[0].hp=35;f.location=80;j.observe(f);assert(!j.recent[0].hp.amount);
        f.party[0].hp=50;f.play_seconds+=4;j.observe(f);assert(!j.recent[0].hp.amount);
        assert(Canvas::width(strong26,"+99,999")+647+12<952-Canvas::width(strong40,"99,999"));
    }
}
static void book() {
    Frame f;
    f.game=Game::X;f.count=1;f.play_seconds=42;
    Journal j;
    auto speak=[&](const std::string& words) {
        std::snprintf(f.line.text,sizeof(f.line.text),"%s",words.c_str());
        j.observe(f);
    };
    speak("One");speak("One");speak("One more");
    assert(j.book().entries.size()==1);
    assert(j.tab==Tab::Dialogue&&j.conversation);
    assert(j.book().entries.front().lines[0]=="One more");
    for(int n=1;n<=15;n++)speak("");
    assert(j.tab==Tab::Home);
    j.act("tab",2);j.act("group",0);speak("Two");
    assert(j.tab==Tab::Journal&&j.group()==0);
    j.act("tab",4);assert(j.act("history",2)&&!j.follow);
    speak("Three");speak("Four");
    assert(j.act("history",-1));
    const auto first=j.book().first();
    speak("Five");assert(j.book().first()==first);
    assert(j.act("history",0));
    assert(j.book().last()==5);
    for(int i=0;i<97;++i)speak("Line "+std::to_string(i)+" ends.");
    assert(j.book().entries.size()==History::capacity);
    while(j.act("history",-1)){}
    assert(!j.book().first());
    speak(std::string(465,'W'));
    assert(!j.book().first()&&j.book().last()==3);
    for(const auto& entry:j.book().entries)
        for(const auto& s:entry.lines)assert(Canvas::width(body31,s)<=968);
    f.play_seconds=15;speak("A different point in time.");
    assert(j.book().entries.size()==1&&j.book().following());
    j.act("game",1);assert(j.book().entries.empty());
    j.act("tab",0);speak("While hidden.");
    assert(!j.conversation);
    f.mode=Mode::Battle;j.follow=true;speak("Stay in combat.");
    assert(j.tab==Tab::Party);
    assert(!j.act("history",1));
}

struct Mock {
    EdenDsmodHostApi host{};
    std::map<std::string,int64_t> values;
    std::string token;
    bool begun=false;
    int images=0;
    int read_flags=0;
    static Mock& get(void* ref){return *static_cast<Mock*>(ref);}
    static void sink(void* p,uint32_t w,uint32_t h,const uint8_t* b,size_t n) {
        assert(w==1240&&h==1080&&n==4*w*h&&b);
        for(size_t i=3;i<n;i+=4)assert(b[i]==255);
        ++get(p).images;
    }
    Mock(){
        host.userdata=this;
        host.read_memory=[](void*,uint64_t,void*,size_t)->uint32_t {return 0;};
        host.is_mapped=[](void*,uint64_t,uint64_t)->uint32_t {return 0;};
        host.get_heap_begin=host.get_heap_end=[](void*)->uint64_t{return 0;};
        host.begin_output=[](void* p){assert(!get(p).begun);get(p).begun=true;};
        host.end_output=[](void* p){assert(get(p).begun);get(p).begun=false;};
        host.publish_i64=[](void* p,const char* k,int64_t v){
            assert(get(p).begun);get(p).values[k]=v;
        };
        host.publish_text=[](void* p,const char* k,const char* value){
            assert(get(p).begun&&!std::strcmp(k,"spira.frame"));get(p).token=value;
        };
        host.get_i64=[](void* p,const char* k,int64_t)->int64_t {
            assert(std::strstr(k,"@flag:spira.")==k);++get(p).read_flags;
            if(!std::strcmp(k,"@flag:spira.atlas.2.6"))return INT64_C(1)<<(311%48);
            return !std::strcmp(k,"@flag:spira.1.1.01");
        };
    }
};
static void abi(){
    assert(!eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION,0));
    assert(!eden_dsmod_get_extensions(0,EDEN_DSMOD_EXT_HASH));
    auto api=eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION,EDEN_DSMOD_MODULE_ABI_HASH);
    auto ext=eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION,EDEN_DSMOD_EXT_HASH);
    assert(api&&ext&&ext->configure&&api->title_id==UINT64_C(0x0100BC300CB48000));
    assert(api->supports_build("1CE9F39DDB8A1A93D95309C346E66D9D00000000000000000000000000000000"));
    assert(!api->supports_build("1CE9F39DDB8A1A93"));
    assert(!api->supports_build("1CE9F39DDB8A1A93D95309C346E66D9D00000000000000000000000000000001"));
    assert(!api->supports_build(nullptr)&&!api->supports_build("1111111111111111"));
    Mock m;
    assert(!api->create(&m.host,nullptr));
    m.host.title_id=api->title_id;
    void* state=api->create(&m.host,nullptr);assert(state);
    ext->configure(state,nullptr);
    auto render=[&]{
        api->tick(state,&m.host);assert(!m.begun);
        assert(ext->load_image(state,&m.host,m.token.c_str(),&m,Mock::sink));
        api->tick(state,&m.host);
        api->tick(state,&m.host);
    };
    api->sample(state,&m.host);assert(m.read_flags==251+2*atlas::Visits::words);
    render();
    auto old=m.token;
    api->tick(state,&m.host);assert(old==m.token);
    assert(!ext->load_image(state,&m.host,"module:spira:0",&m,Mock::sink));
    assert(!ext->load_image(state,&m.host,"module:spira:1b",&m,Mock::sink));
    assert(!ext->on_action(state,"tab",5)&&!ext->on_action(state,"group",3));
    auto action=[&](const char* a,int v){
        assert(ext->on_action(state,a,v));render();
    };
    assert(m.values["spira.launcher"]&&!m.values["spira.navigation"]&&!m.values["spira.waiting"]);
    assert(!ext->on_action(state,"tab",1)&&!ext->on_action(state,"game",0));
    assert(!ext->on_action(state,"shortcut",0)&&!ext->on_action(state,"browse",2));
    action("browse",0);
    assert(m.values["spira.hub"]&&!m.values["spira.animating"]);
    action("tab",2);
    assert(m.values["spira.animating"]);
    assert(!m.values["spira.launcher"]&&m.values["spira.navigation"]&&m.values["spira.overview"]);
    action("group",1);assert(!m.values["spira.animating"]);assert(m.values["spira.row.0"]==10100);
    assert(ext->on_action(state,"turn",-1));
    assert(!ext->on_action(state,"reveal",1));
    api->tick(state,&m.host);
    assert(!m.values["spira.row.0"]&&!m.values["spira.guide"]);
    assert(ext->load_image(state,&m.host,m.token.c_str(),&m,Mock::sink));
    api->tick(state,&m.host);
    assert(!m.values["spira.row.0"]);
    api->tick(state,&m.host);
    assert(m.values["spira.row.0"]==10124);
    assert(!m.values["spira.row.2"]&&!m.values["spira.note.2"]);
    assert(ext->on_action(state,"reveal",1));
    assert(!ext->on_action(state,"reveal",1));
    render();
    action("reveal",1);action("tab",4);
    assert(m.values["spira.history"]&&!m.values["spira.row.0"]&&!m.values["spira.paged"]);
    assert(!ext->load_image(state,&m.host,old.c_str(),&m,Mock::sink));
    action("history",2);action("game",1);action("tab",2);action("group",0);
    assert(m.values["spira.row.0"]==20000&&!m.values["spira.history"]);
    assert(m.images==12);
    assert(m.values["spira.back"]);
    action("group",-1);
    action("tab",1);
    assert(m.values["spira.map"]&&!m.values["spira.picture"]);
    assert(!m.values["spira.step"]&&!m.values["spira.guide"]&&!m.values["spira.history"]);
    assert(!ext->on_action(state,"pin",INT64_MAX)&&!ext->on_action(state,"chart",7));
    assert(m.values["spira.memory"]);
    action("chart",3);
    assert(m.values["spira.confirm"]&&!m.values["spira.picture"]);
    assert(ext->on_action(state,"chart",7));
    api->tick(state,&m.host);
    // Gestures are owned by the host. Rejecting the module tap alone
    // would still allow pinch or drag to move the incoming picture.
    assert(!m.values["spira.picture"]&&!m.values["spira.local"]);
    assert(ext->load_image(state,&m.host,m.token.c_str(),&m,Mock::sink));
    api->tick(state,&m.host);assert(!m.values["spira.picture"]);
    api->tick(state,&m.host);
    assert(m.values["spira.picture"]&&m.values["spira.open"]);
    assert(ext->on_action(state,"chart",1));
    api->tick(state,&m.host);assert(!m.values["spira.picture"]);
    render();
    assert(m.values["spira.picture"]&&!m.values["spira.open"]);
    action("tab",3);
    assert(m.values["spira.loadout"]&&!m.values["spira.map"]);
    assert(!m.values["spira.gearrows"]&&!m.values["spira.fight"]);
    assert(!ext->on_action(state,"gear_row",0)&&!ext->on_action(state,"reveal",1));
    action("loadout",1);
    assert(!m.values["spira.outfit"]&&!ext->on_action(state,"outfit",0));
    action("loadout",2);
    action("tab",5);
    assert(m.values["spira.hub"]&&!m.values["spira.launcher"]&&!m.values["spira.loadout"]);
    action("game",0);
    assert(m.values["spira.hub"]&&!m.values["spira.animating"]);
    action("hub",4);
    assert(m.values["spira.back"]&&!m.values["spira.animating"]);
    api->destroy(state);
}
int main(){
    story_safety();collection();battle_changes();book();abi();
    std::cout<<"250 spoiler-safe entries, session dialogue and companion ABI passed\n";
}
