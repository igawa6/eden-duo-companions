#include "ui/view.h"
#include "ui/growth.h"
#include "profile_sample.h"
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace spira;
using namespace spira::ui;

namespace {
void ap_curve(){
    x::Progress g=demo::example(0);
    x::ApCurve rule{3,13,7,32123};
    g.carried=0;
    g.spent=0;
    g.levels=0;
    assert(rule.target(g)==7);
    g.levels=3;
    // Floor each term individually. Rounding after adding would give 40.
    assert(rule.target(g)==39);
    g.spent=2;
    g.levels=1;
    assert(rule.target(g)==39);
    g.carried=38;
    assert(rule.target(g)==39);
    // During an AP award the counters can be ahead of the level.
    for(auto amount:{39u,40u,999999999u}){
        g.carried=amount;
        assert(!rule.target(g));
    }
    g.carried=0;
    g.spent=99;
    assert(rule.target(g)==43707); // Exactly 100 still uses the curve.
    g.spent=100;
    assert(rule.target(g)==32123);
    g.spent=101;
    g.levels=98;
    assert(rule.target(g)==32123);
    g.levels=99;
    assert(!rule.target(g));
    g.levels=-1;
    assert(!rule.target(g));
    g.levels=1;
    g.hero=7;
    assert(!rule.target(g)&&!g.equipped());
}

// A reordered archive containing one invented player table. The fallback
// directory lookup must verify the language component and the table bounds.
struct Archive {
    static constexpr char path[]="test/new_uspc/battle/kernel/ply_rom.bin";
    static constexpr unsigned dir=80,body=dir+4+sizeof(path)+2, length=20+44*20;
    std::array<uint8_t,body+length> bytes{};
    unsigned reads=0;
    bool mounted=false,partial=false;
    EdenDsmodHostApi host{};
    void put(unsigned at,unsigned value){
        bytes.at(at)=uint8_t(value);
        bytes.at(at+1)=uint8_t(value>>8);
    }
    Archive(){
        std::memcpy(bytes.data(),"SRYK",4);
        put(4,body);put(8,1);put(56,length);put(64,body);
        put(dir,4+sizeof(path));
        std::memcpy(bytes.data()+dir+4,path,sizeof(path));
        put(body-2,length);
        put(body+10,19);put(body+12,44);put(body+14,880);
        for(unsigned i=0;i<7;++i){
            const auto pos=body+20+44*i;
            bytes[pos+17]=3;bytes[pos+18]=13;bytes[pos+19]=uint8_t(7+i);
            put(pos+20,32123+i);
        }
        host.userdata=this;
        host.get_i64=[](void* ptr,const char* name,int64_t)->int64_t{
            assert(!std::strcmp(name,"__source:romfs"));
            return static_cast<Archive*>(ptr)->mounted;
        };
        host.read_romfs=[](void* ptr,const char* name,uint64_t at,void* dest,size_t n)->size_t{
            auto& file=*static_cast<Archive*>(ptr);
            assert(file.mounted&&!std::strcmp(name,"data/FFX_Data.vbf"));
            ++file.reads;
            if(!dest)return file.bytes.size();
            assert(at<=file.bytes.size()&&n<=file.bytes.size()-at);
            if(file.partial&&at==body&&n)--n;
            std::memcpy(dest,file.bytes.data()+at,n);
            return n;
        };
    }
};

void local_table(){
    Archive file;
    auto g=demo::example(0);
    g.spent=0;g.levels=0;g.carried=0;
    GrowthTable table;
    assert(!table.target(nullptr,g)&&!table.target(&file.host,g)&&!file.reads);
    file.mounted=true;
    assert(table.target(&file.host,g)==7&&file.reads);
    const auto once=file.reads;
    for(unsigned i=0;i<7;++i){
        g.hero=uint8_t(i);
        assert(table.target(&file.host,g)==7+i);
        g.spent=101;
        assert(table.target(&file.host,g)==32123+i);
        g.spent=0;
    }
    assert(file.reads==once);
    file.partial=true;
    assert(!GrowthTable{}.target(&file.host,g));
    file.partial=false;
    file.bytes[Archive::dir+4+5]='z';
    assert(!GrowthTable{}.target(&file.host,g));

    auto* data=file.bytes.data()+Archive::body;
    for(unsigned n=0;n<Archive::length;++n)
        assert(!GrowthTable::decode(data,n,0).linear);
    assert(!GrowthTable::decode(nullptr,900,0).linear);
    assert(!GrowthTable::decode(data,900,7).linear);
    assert(!GrowthTable::decode(data,900+65537,0).linear);
    for(unsigned pos:{8,10,12,14,39,43}){
        auto save=data[pos];
        data[pos]=pos==39?0:0xff;
        assert(!GrowthTable::decode(data,900,0).linear);
        data[pos]=save;
    }
    file.put(Archive::body+40,0);
    assert(!GrowthTable::decode(data,900,0).linear);
}

void selection(){
    using Panel=PartyFocus::Panel;
    Journal j;
    Frame f;
    f.game=Game::X;f.count=5;f.play_seconds=90;
    const char* names[]={"Rikku","Tidus","Auron","Lulu","Seymour"};
    const int ids[]={6,0,2,5};
    for(int i=0;i<5;++i){
        f.party[i].name=names[i];
        f.party[i].active=i<3;
        if(i!=4)f.party[i].growth=demo::example(ids[i]);
    }
    j.observe(f);
    assert(!j.act("profile",1)&&!j.act("modes",1));
    assert(j.act("hub",1)&&j.profile.detail(f)&&j.profile.index==0);
    const auto status=j.slot();
    assert(!j.act("profile",-1)&&!j.act("profile",3)&&!j.act("modes",1));
    auto next=f;
    next.party[0].growth.carried++;
    assert(!j.profile.changed(f,next)); // No change to visible Status.
    next.party[0].growth.drive=13;
    assert(j.profile.changed(f,next));
    assert(j.act("profile",1)&&j.slot()!=status);
    next.party[0].growth.drive=2;
    assert(j.profile.changed(f,next));
    const auto growth=j.slot();
    assert(j.act("profile",2)&&j.slot()!=growth&&!j.act("profile",2));
    assert(!j.act("modes",0)&&!j.act("modes",5));
    const auto first=j.slot();
    assert(j.act("modes",-1)&&j.profile.mode_page==2&&j.slot()!=first);
    assert(j.act("modes",1)&&j.slot()==first&&j.act("modes",1));
    std::swap(f.party[0],f.party[3]);
    f.party[3].active=false;
    f.party[0].active=true;
    f.mode=Mode::Battle;
    j.observe(f);
    assert(j.profile.index==3&&j.party_page==1&&j.profile.mode_page==1);
    assert(j.act("turn",-1)&&j.party_page==0&&j.profile.panel==Panel::Modes);
    assert(j.act("turn",1)&&j.profile.mode_page==1);
    assert(j.act("turn",1)&&j.profile.index==4&&!j.profile.detail(f));
    assert(j.profile.panel==Panel::Status&&!j.act("profile",1)&&!j.act("modes",1));
    assert(j.act("turn",1)&&j.profile.index==0&&j.profile.mode_page==0);
    assert(j.act("profile",2)&&j.act("modes",1)&&j.act("member",-1));
    assert(j.act("member",0)&&j.profile.panel==Panel::Status&&j.profile.mode_page==0);
    assert(j.act("profile",1));
    f.play_seconds=30;
    j.observe(f);
    assert(!j.profile.open());
    f.game=Game::X2;
    j.observe(f);
    assert(j.tab==Tab::Party&&j.act("member",0)&&!j.act("profile",1)&&!j.act("modes",-1));
}
} // namespace

int main(){
    ap_curve();
    local_table();
    selection();
    std::puts("Sphere Level thresholds, player table validation and Overdrive navigation passed");
}
