#include "dsmod_module_extensions.h"
#include "ui/journal.h"
#include "x/reader.h"
#include "x2/reader.h"
#include <cassert>
#include <chrono>
#include <cstring>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace spira;
using namespace spira::ui;

static void goals(){
    Journal j;
    assert(!j.act("goal",0));
    for(bool game:{false,true}){
        assert(j.act(game?"game":"browse",game));
        assert(j.goal().group<0);
        for(int g=0;g<tracker::groups(game);g++){
            const auto& group=tracker::group(game,g);
            for(int i=0;i<group.size;i++){
                j.act("tab",2);
                j.select_entry(g,i);
                j.act("reveal",0);
                j.act("reveal",1);
                assert(j.act("goal",0)&&j.pinned(i));
                Goal restored=Goal::decode(game,j.goal().code());
                assert(restored.group==g&&restored.row==i);
                assert(j.act("tab",5)&&!j.act("goal",0));
                assert(j.act("hub",4)&&j.selected()==i&&j.offset()==i/rows);
                assert(!j.known(g,i)&&!j.list_open&&!j.show_hint());
                j.flags[game][g]=tracker::mask(group);
                assert(!j.act("goal",1));
                const int target=(i+1)%group.size;
                j.flags[game][g]^=UINT64_C(1)<<target;
                assert(j.act("goal",1)==(target!=i));
                assert(j.selected()==target&&j.pinned(i));
                assert(!j.act("goal",1));
                j.flags[game][g]=0;
            }
            assert(Goal::decode(game,g*64+group.size+1).group<0);
        }
        assert(Goal::decode(game,INT64_MAX).group<0&&Goal::decode(game,-1).group<0);
    }
    j.act("game",0);assert(j.act("tab",5)&&j.act("hub",4));
    assert(j.pinned(j.selected())&&j.act("goal",0)&&j.goal().group<0);
    assert(j.goals[1].group>=0);
}

static void story_safety() {
    int checked=0;
    for(int game:{0,1}) {
        Journal j;
        assert(!j.act("group",1));
        assert(j.act("browse",game));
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
        assert(!j.act("game",1-game)&&j.group()==1&&!j.show_hint());
        assert(j.x2==bool(game)&&j.known(1,0));
        assert(!j.automatic(1));
        assert(j.act("tab",0)&&j.active()&&j.pages()==1);
        f.count=8;j.observe(f);assert(j.pages()==3);
        j.act("turn",-1);assert(j.offset()==2);f.count=2;j.observe(f);
        assert(j.offset()==0);
    }
    assert(checked==250);
}

static void collections(){
    Journal j;
    Frame f;
    f.game=Game::X;f.count=1;f.play_seconds=120;f.mode=Mode::Field;
    j.observe(f);
    assert(j.needs_captures()&&!j.act("fiends",0));
    f.count=3;j.observe(f);
    assert(!j.needs_captures());
    assert(j.act("tab",int(Tab::Journal))&&j.needs_captures());
    assert(j.act("fiends",0)&&j.collecting()&&j.fiends.page==Fiends::Areas);
    assert(!j.act("fiends",7)&&!j.act("group",5)&&!j.act("fiends",23));
    assert(j.act("fiends",10)&&j.fiends.area==0&&!j.fiends.names);
    assert(j.act("fiends",8)&&j.fiends.area==12);
    for(int i=0;i<captures::area_count;i++){
        assert(j.act("fiends",9)&&j.fiends.area==i);
        assert(j.act("fiends",1)&&j.fiends.page==Fiends::Areas);
        assert(j.act("fiends",10+i)&&j.fiends.area==i);
    }
    j.flags[0][5]=1;
    f.arena.known=true;
    for(int id:{8,27,15})f.arena.counts[id]=1;
    j.observe(f);
    assert(j.automatic(5)==2&&j.marks(5)==3&&j.flags[0][5]==1);
    assert(j.act("fiends",7)&&j.fiends.area==1);
    for(int next:{5,10,1})assert(j.act("fiends",5)&&j.fiends.target==next);
    f.arena.counts.fill(10);
    j.observe(f);
    assert(captures::reached(f.arena,10)==102&&!j.act("fiends",7));
    assert(j.automatic(5)==0x1fff&&j.flags[0][5]==1);
    f.arena={};
    j.observe(f);
    assert(j.marks(5)==1&&captures::reached(f.arena,1)==-1);
    assert(j.act("fiends",2)&&j.fiends.names);
    --f.play_seconds;
    j.observe(f);
    assert(!j.collecting()&&!j.fiends.names);
    assert(j.act("group",5)&&!j.act("fiends",0));
    j.select_entry(5,1);
    assert(j.act("goal",0)&&j.act("tab",int(Tab::Home))&&j.needs_captures());
    f.arena.known=true;
    for(int id:{8,27,15})f.arena.counts[id]=1;
    j.observe(f);
    assert(j.goal().row==1&&j.automatic(5)==2&&j.marks(5)==3);
    assert(j.act("hub",4)&&j.pinned(1)&&j.act("goal",0));
    assert(j.act("tab",int(Tab::Home))&&!j.needs_captures());
    f.game=Game::X2;
    j.observe(f);
    assert(!j.needs_captures()&&j.act("tab",int(Tab::Journal))&&!j.needs_captures());
    assert(j.act("fiends",0)&&j.needs_captures()&&j.fiends.page==Fiends::Roster);
    assert(!j.act("fiends",2)&&!j.act("fiends",5)&&!j.act("fiends",10));
    assert(j.act("fiends",4)&&j.fiends.page==Fiends::Cups);
    assert(j.act("fiends",2)&&j.fiends.names);
    assert(j.act("fiends",3)&&!j.fiends.names&&j.fiends.page==Fiends::Roster);
    assert(j.act("fiends",1)&&!j.collecting()&&!j.needs_captures());
    assert(j.act("fiends",0));
    j.observe({});
    assert(!j.collecting()&&!j.needs_captures());
    j.set_program(Game::Unknown);
    assert(j.launcher()&&!j.act("fiends",0));
}

static void collection(){
    Journal j;
    assert(j.launcher()&&!j.active()&&!j.can_switch_game());
    assert(!j.act("game",1));
    for(auto game:{Game::X,Game::X2}){
        const bool sequel=game==Game::X2;
        // Browsing notes must never launch a game or mark any room visited.
        assert(j.act("browse",!sequel)&&j.tab==Tab::Home&&j.x2!=sequel);
        assert(j.can_switch_game());
        assert(j.act("game",sequel)&&j.x2==sequel);
        assert(j.act("game",!sequel)&&j.x2!=sequel);
        assert(j.act("hub",4)&&j.group()==0);
        assert(j.act("tab",5)&&!j.launcher()&&j.x2!=sequel);
        assert(j.act("tab",2));
        j.set_program(game);
        assert(!j.launcher()&&!j.active()&&j.x2==sequel&&!j.chart().live());
        assert(j.tab==Tab::Home&&!j.act("browse",0));
        assert(!j.can_switch_game()&&!j.act("game",0)&&!j.act("game",1));
        assert(j.tab==Tab::Home&&j.x2==sequel);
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
        if(!sequel){
            f.count=4;
            j.observe(f);
            assert(j.act("turn",1)&&j.party_page==1);
            assert(j.act("tab",int(Tab::Home))&&j.party_page==0);
        }
        const auto before_load=j.tab;
        j.observe({});
        assert(!j.launcher()&&!j.active()); // A load only clears the party.
        assert(!j.can_switch_game()&&!j.act("game",!sequel)&&j.x2==sequel);
        j.set_program(game);
        assert(j.tab==before_load);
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
    assert(!j.act("game",1)&&!j.books[0].entries.empty()&&j.books[1].entries.empty());
    j.act("tab",0);speak("While hidden.");
    assert(!j.conversation);
    f.mode=Mode::Battle;j.follow=true;speak("Stay in combat.");
    assert(j.tab==Tab::Party);
    assert(!j.act("history",1));
}

struct Mock {
    EdenDsmodHostApi host{};
    std::map<std::string,int64_t> values;
    std::string token,visible;
    bool begun=false;
    int images=0;
    int read_flags=0;
    int64_t saved_goal=0;
    // Both choices can occupy one launcher mapping. A title screen has a
    // synthetic header only. The progression test also supplies field data.
    std::vector<uint8_t> field;
    static constexpr uint64_t base=0x7100000000ull;
    uint8_t header[0x60]{};
    uint64_t span=0;
    int data_reads=0;
    void mount(Game game){
        if(game==Game::Unknown){span=0;return;}
        const bool sequel=game==Game::X2;
        const uint32_t image=sequel?x2::detail::kImageSize:x::image_size;
        const uint32_t writable=0x3000;
        span=writable+(sequel?x2::detail::kWritableSize:x::data_size);
        auto put=[&](int at,uint32_t v){
            for(int b=0;b<4;b++)header[at+b]=uint8_t(v>>(8*b));
        };
        std::memcpy(header+0x10,"NRO0",4);
        put(0x18,image);
        put(0x24,0x1000);put(0x28,0x1000);put(0x2c,0x2000);
        put(0x30,writable);put(0x34,image-writable);put(0x38,uint32_t(span-image));
        std::memcpy(header+0x40,sequel?x2::detail::kModuleBuild:x::program_id,32);
    }
    bool mapped(uint64_t at,uint64_t size)const{
        return at>=base&&at-base<span&&size&&size<=span-(at-base);
    }
    static Mock& get(void* ref){return *static_cast<Mock*>(ref);}
    static void sink(void* p,uint32_t w,uint32_t h,const uint8_t* b,size_t n) {
        assert(w==1240&&h==1080&&n==4*w*h&&b);
        for(size_t i=3;i<n;i+=4)assert(b[i]==255);
        ++get(p).images;
    }
    Mock(){
        host.userdata=this;
        host.read_memory=[](void* p,uint64_t at,void* out,size_t n)->uint32_t {
            auto& m=get(p);
            if(!m.mapped(at,n))return 0;
            if(at-base+n>sizeof m.header){
                ++m.data_reads;
                const auto start=base+0x3000+x::live_offset-0x40;
                if(at<start||at-start>=m.field.size()||n>m.field.size()-(at-start))return 0;
                std::memcpy(out,m.field.data()+(at-start),n);
                return 1;
            }
            std::memcpy(out,m.header+(at-base),n);
            return 1;
        };
        host.is_mapped=[](void* p,uint64_t at,uint64_t n)->uint32_t {return get(p).mapped(at,n);};
        host.get_heap_begin=host.get_heap_end=[](void*)->uint64_t{return 0;};
        host.begin_output=[](void* p){assert(!get(p).begun);get(p).begun=true;};
        host.end_output=[](void* p){assert(get(p).begun);get(p).begun=false;};
        host.publish_i64=[](void* p,const char* k,int64_t v){
            assert(get(p).begun);get(p).values[k]=v;
        };
        host.publish_text=[](void* p,const char* k,const char* value){
            assert(get(p).begun&&(!std::strcmp(k,"spira.frame")||!std::strcmp(k,"spira.next")));
            if(!std::strcmp(k,"spira.frame"))get(p).visible=value;
            get(p).token=value;
        };
        host.get_i64=[](void* p,const char* k,int64_t)->int64_t {
            if(!std::strncmp(k,"@view_touch_",12))return 0;
            assert(std::strstr(k,"@flag:spira.")==k);++get(p).read_flags;
            if(!std::strcmp(k,"@flag:spira.goal.2"))return get(p).saved_goal;
            if(!std::strcmp(k,"@flag:spira.atlas.2.6"))return INT64_C(1)<<(311%48);
            return !std::strcmp(k,"@flag:spira.1.1.01");
        };
    }
};

static void launch(const EdenDsmodModuleApi& api,const EdenDsmodModuleExtensions& ext){
    Mock m;
    m.host.title_id=api.title_id;
    m.host.main_base=Mock::base+(5ull<<30);
    auto* state=api.create(&m.host,nullptr);assert(state);
    ext.configure(state,nullptr);
    auto tap=[&](const char* name,int value){return ext.on_action(state,name,value);};
    auto tick=[&]{api.tick(state,&m.host);};
    auto deliver=[&]{
        assert(ext.load_image(state,&m.host,m.token.c_str(),&m,Mock::sink));
        tick();tick();
    };
    // Observe the real reader throttle without changing module state.
    auto next=std::chrono::steady_clock::now();
    auto sample=[&]{
        std::this_thread::sleep_until(next);
        m.data_reads=0;
        api.sample(state,&m.host);
        next=std::chrono::steady_clock::now()+std::chrono::milliseconds(200);
        tick();
    };
    auto& v=m.values;
    auto browse=[&]{
        assert(v["spira.launcher"]&&tap("browse",1));
        assert(!tap("game",0));
        tick();
        assert(!v["spira.switch_game"]&&!tap("game",0));
        deliver();
        assert(v["spira.switch_game"]&&v["spira.sequel"]&&v["spira.guidehome"]);
    };
    auto title=[&](Game game){
        const auto held=m.token;
        m.mount(game);sample();
        assert(m.token!=held&&m.data_reads&&v["spira.sequel"]==(game==Game::X2));
        // Even when the previous guide has the same layout, hold Home
        // until delivery and decline old selector actions on either side.
        assert(!v["spira.launcher"]&&!v["spira.switch_game"]&&!v["spira.hub"]);
        assert(ext.load_image(state,&m.host,held.c_str(),&m,Mock::sink));
        tick();
        assert(!v["spira.hub"]); // Replaying the held image cannot unlock its replacement.
        assert(!tap("hub",4)&&!tap("game",0)&&!tap("browse",1));
        deliver();
        assert(v["spira.hub"]&&v["spira.guidehome"]&&!v["spira.animating"]);
        assert(!v["spira.switch_game"]&&!tap("game",0)&&!tap("game",1));
        // A second tap can return to the painted tab before a frame is
        // requested. Neither game's Home should flash in that case.
        assert(tap("tab",2)&&tap("tab",5));
        tick();
        assert(!v["spira.animating"]);
        deliver();
        assert(v["spira.hub"]&&!v["spira.animating"]);
    };
    sample();deliver();browse();title(Game::X2);
    title(Game::X);
    // Reject an almost matching build at the reused address. The first
    // miss should neither interpret data nor release the previous title.
    m.mount(Game::X2);
    m.header[0x5f]^=1;
    sample();
    assert(!m.data_reads&&!v["spira.sequel"]&&!v["spira.launcher"]&&!v["spira.switch_game"]);
    title(Game::X2);
    m.mount(Game::Unknown);
    for(int i=0;i<2;i++){
        sample();
        assert(!v["spira.launcher"]&&!v["spira.switch_game"]&&v["spira.sequel"]);
    }
    sample();deliver();
    assert(v["spira.launcher"]&&!v["spira.navigation"]&&!v["spira.hub"]);
    browse();title(Game::X);

    // Drive the real sampler and image queue through AP, an unlock and a
    // clock rollback. A stable reading should not submit another image.
    constexpr size_t player=0x40+0x55cc,lineup=0x40+0x3d58;
    m.field.resize(player+8*0x94);
    std::fill_n(m.field.data()+lineup,20,0xff);
    m.field[lineup]=0;
    m.field[0x40]=106;
    m.field[0x40+0xbc]=90;
    for(unsigned i=0;i<7;++i){
        auto* row=m.field.data()+player+i*0x94;
        row[0x1c]=row[0x24]=150;
        row[0x20]=row[0x28]=30;
        row[0x3a]=100;
    }
    auto* hero=m.field.data()+player;
    hero[0x2c]=1;
    hero[0x14]=100;hero[0x18]=4;
    hero[0x38]=2;hero[0x88]=4;hero[0x60]=1;
    sample();deliver();
    assert(v["spira.hub"]&&!v["spira.guidehome"]&&!tap("profile",1));
    assert(tap("hub",1));tick();deliver();
    assert(v["spira.profile"]&&!v["spira.modes"]&&tap("profile",1));
    tick();
    assert(!v["spira.profile"]&&!tap("profile",2)&&!v["spira.animating"]);
    deliver();
    auto saved=m.token;
    sample();
    assert(m.token==saved&&v["spira.profile"]);
    ++hero[0x14];++hero[0x18];
    sample();
    assert(m.token!=saved&&!v["spira.animating"]);deliver();
    assert(tap("profile",2));tick();
    assert(!v["spira.modes"]&&!tap("modes",1));
    deliver();
    assert(v["spira.modes"]&&!v["spira.animating"]);
    saved=m.token;
    hero[0x60]=0;
    sample();assert(m.token!=saved);deliver(); // Pending
    saved=m.token;
    hero[0x88]|=1;
    sample();assert(m.token!=saved);deliver(); // Learned
    saved=m.token;
    hero[0x38]=0;
    sample();assert(m.token!=saved);deliver(); // Active
    assert(tap("modes",1));tick();deliver();
    assert(v["spira.modes"]&&!v["spira.animating"]);
    m.field[0x40+0xbc]=10;
    sample();deliver();
    assert(v["spira.members"]==1&&!v["spira.profile"]&&!v["spira.modes"]);
    assert(!tap("profile",2)&&!tap("modes",1));
    api.destroy(state);
}

static void movie_queue(const EdenDsmodModuleApi& api,const EdenDsmodModuleExtensions& ext){
    Mock m;
    m.host.title_id=api.title_id;
    m.host.get_i64=[](void* p,const char* key,int64_t fallback)->int64_t{
        return !std::strcmp(key,"@flag:spira.pad")?Mock::get(p).values["focus"]:fallback;
    };
    void* s=api.create(&m.host,nullptr);assert(s);
    auto tick=[&]{api.tick(s,&m.host);};
    auto deliver=[&]{assert(ext.load_image(s,&m.host,m.token.c_str(),&m,Mock::sink));};
    tick();
    assert(!m.values["spira.prefetch"]&&m.visible==m.token);
    deliver();tick();tick();
    const auto first=m.visible;
    m.values["focus"]=1;tick();
    const auto second=m.token;
    assert(m.values["spira.prefetch"]&&second!=first&&m.visible==first);
    m.values["focus"]=2;tick();
    assert(m.visible==first&&m.token==second);
    deliver();tick();
    assert(m.visible==second&&m.token!=second&&m.values["spira.prefetch"]);
    // A tap still takes priority over a pending focus frame.
    assert(ext.on_action(s,"browse",1));tick();
    assert(m.token==m.visible&&!m.values["spira.prefetch"]&&!m.values["spira.launcher"]);
    api.destroy(s);
}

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
    launch(*api,*ext);
    movie_queue(*api,*ext);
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
    api->sample(state,&m.host);assert(m.read_flags==253+2*atlas::Visits::words);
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
    assert(!ext->on_action(state,"launch",-1));
    assert(!ext->on_action(state,"launch",int64_t(1240)<<32));
    assert(!ext->on_action(state,"launch",(int64_t(1085)<<32)|1080));
    assert(ext->on_action(state,"launch",(int64_t(650)<<32)|120));
    assert(!ext->on_action(state,"launch",1));
    render();
    assert(m.values["spira.hub"]&&!m.values["spira.animating"]&&m.values["spira.switch_game"]);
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
    action("goal",0);
    assert(m.values["spira.atlas.sync"]&&m.values["spira.goal.2"]==1);
    assert(!m.values["spira.goal.1"]&&!m.values["spira.animating"]);
    assert(m.values["spira.atlas.2.6"]==(INT64_C(1)<<(311%48)));
    // The pin lands between ticks. Clearing it before a poll must still save zero.
    m.saved_goal=1;
    action("goal",0);
    assert(m.values["spira.atlas.sync"]&&!m.values["spira.goal.2"]);
    m.saved_goal=0;
    api->tick(state,&m.host);assert(!m.values["spira.atlas.sync"]);
    action("goal",0);
    m.saved_goal=1;
    api->tick(state,&m.host);assert(!m.values["spira.atlas.sync"]);
    action("goal",1);
    action("tab",5);
    action("hub",4);
    assert(m.values["spira.guide"]&&!m.values["spira.animating"]);
    action("goal",0);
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

    state=api->create(&m.host,nullptr);
    assert(state);
    m.saved_goal=Goal{2,7}.code();
    ext->configure(state,nullptr);
    api->sample(state,&m.host);render();
    action("browse",1);action("hub",4);
    assert(m.values["spira.row.1"]==20207&&!m.values["spira.atlas.sync"]);
    api->destroy(state);
}
int main(){
    goals();story_safety();collection();collections();battle_changes();book();abi();
    std::cout<<"250 spoiler-safe entries, session dialogue and companion ABI passed\n";
}
