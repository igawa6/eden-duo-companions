#include "ui/status.h"
#include "ui/view.h"
#include "../icons/portrait_fixture.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

using namespace spira;
using namespace spira::ui;

// A synthetic face with a different color in each corner exposes any
// circular mask, flipped image or clipped shoulder on the actual rows.
static void row_faces(bool sequel){
    portrait_test::Fixture file(sequel,sequel?
        "ffx-2_data/gamedata/ps3data/menu/cloudsavetex/nvn/1_1.dds.phyre":
        "ffx_data/gamedata/ps3data/menu/cloudsavetex/nvn/face01.dds.phyre",
        sequel?4242:2704,256,256,sequel?24064:0);
    Journal j;
    Frame f{};
    f.game=sequel?Game::X2:Game::X;
    f.mode=Mode::Field;
    f.count=3;
    for(int i=0;i<6;i++){
        f.party[i].active=i<3;
        f.party[i].name=sequel?"Yuna":"Tidus";
        f.party[i].status=sequel?"Gunner":nullptr;
    }
    j.observe(f);
    View view;
    assert(j.tab==Tab::Home);
    struct Crop {int y,side;};
    auto check=[&](int left,std::initializer_list<Crop> rows){
        const auto requests=file.requests;
        const auto fallback=view.paint(j).pixels;
        assert(file.requests==requests);
        const auto& pixels=view.paint(j,&file.host).pixels;
        assert(file.requests);
        for(auto [y,side]:rows){
            const int right=left+side-1,bottom=y+side-1;
            assert(pixels[y*W+left]==0xffff0000u&&pixels[y*W+right]==0xff00ffffu);
            assert(pixels[bottom*W+left]==0xff00ff00u&&pixels[bottom*W+right]==0xff0000ffu);
            for(int edge:{y-1,bottom+1})
                for(int x=left;x<=right;++x)assert(pixels[edge*W+x]==fallback[edge*W+x]);
            for(int edge:{left-1,right+1})
                for(int i=y;i<=bottom;++i)assert(pixels[i*W+edge]==fallback[i*W+edge]);
        }
    };
    check(508,{{257,174},{443,174},{629,174}});
    // X-2 Party has a separate dressphere emblem on an artwork miss.
    if(sequel)return;
    for(auto mode:{Mode::Field,Mode::Battle}){
        f.mode=mode;
        f.count=3;
        j.observe(f);
        assert(j.act("tab",int(Tab::Party)));
        check(45,{{261,178},{454,178},{647,178}});
        // One or two visible members get taller rows, including reserves.
        for(int n:{1,2,4,5,6}){
            f.count=n;
            j.observe(f);
            assert(j.act("tab",int(Tab::Party)));
            if(n>3)assert(j.act("turn",1)&&j.party_page==1);
            if(n==1||n==4)check(45,{{261,310}});
            else if(n==2||n==5)check(45,{{261,274},{549,276}});
            else check(45,{{261,178},{454,178},{647,178}});
        }
    }
}

// Exercise the same views as the mounted menu, without a save or any game
// files. A changing gauge must not move other allies, headings or tabs.
static void readings(Game game){
    const bool x2=game==Game::X2;
    Journal j;
    View view;
    Frame f{};
    f.game=game;
    f.count=3;
    f.mode=Mode::Field;
    f.play_seconds=120;
    f.party[0]={x2?"Yuna":"Tidus",x2?"Songstress":nullptr,99999,99999,9999,9999,
                x2?-1:100,true,x2?99:-1};
    f.party[1].name=x2?"Rikku":"Lulu";
    f.party[2].name=x2?"Paine":"Auron";
    j.observe(f);
    auto update=[&](int left,int top,int right,int bottom){
        const auto before=view.paint(j).pixels;
        assert(before==view.paint(j).pixels);
        f.party[0].hp=f.party[0].hp==1?99999:1;
        j.observe(f);
        const auto& after=view.paint(j).pixels;
        int changed=0;
        for(int y=0;y<H;++y)for(int x=0;x<W;++x){
            if(before[y*W+x]==after[y*W+x])continue;
            assert(x>=left&&x<right&&y>=top&&y<bottom);
            ++changed;
        }
        assert(changed>100);
    };
    assert(j.tab==Tab::Home);
    // No ally update should change another row or a left-hand command.
    update(506,255,1197,433);
    {
        // The same MP line in both themes updates its number and bar
        // without disturbing HP, the ally name, level or Overdrive.
        const auto before=view.paint(j).pixels;
        f.party[0].mp=5;
        j.observe(f);
        const auto& after=view.paint(j).pixels;
        int differences=0;
        for(int y=0;y<H;++y)for(int x=0;x<W;++x){
            if(before[y*W+x]==after[y*W+x])continue;
            assert(x>=820&&x<1197&&y>=366&&y<425);
            ++differences;
        }
        assert(differences>0);
        assert(before[410*W+1000]!=after[410*W+1000]);
    }
    assert(j.act("hub",1)&&j.profile.index==0);
    update(503,280,1197,415);
    assert(j.act("member",-1)&&!j.profile.open());
    update(526,253,1197,446);
    f.mode=Mode::Battle;
    j.observe(f);
    update(526,253,1197,446);
    assert(j.recent[0].hp.amount==99998);
    assert(j.act("member",0));
    update(503,280,1197,415);
    assert(j.recent[0].hp.amount==-99998);
}

int main(){
    assert(status_amount(-1)=="--"&&status_amount(0)=="0");
    assert(status_amount(999999999)=="999,999,999");
    assert(play_time_text(-1)=="--:--"&&play_time_text(3599)=="00:59");
    assert(play_time_text(3600000)=="1000:00");
    row_faces(false);
    row_faces(true);
    readings(Game::X);
    readings(Game::X2);
    Frame f{};
    f.game=Game::X;
    f.count=4;
    f.party[0].name="Tidus";
    f.party[1].name="Yuna";
    f.party[2].name="Lulu";
    f.party[3].name="Wakka";
    PartyFocus profile;
    int page=1;
    assert(profile.gate(f,page)==1);
    assert(!profile.act(f,page,"member",1));
    assert(!profile.act(f,page,"member",-1));
    assert(profile.act(f,page,"member",0)&&profile.index==3);
    assert(profile.gate(f,page)==4);
    assert(!profile.act(f,page,"member",0));
    assert(profile.act(f,page,"turn",1)&&profile.index==0&&page==0);
    assert(profile.act(f,page,"turn",-1)&&profile.index==3&&page==1);
    Frame next=f;
    std::swap(next.party[0],next.party[3]);
    profile.sync(f,next,page);
    assert(page==0&&profile.index==0);
    assert(!profile.changed(f,next));
    next.loadout.gear_known=true;
    assert(profile.changed(f,next));
    assert(profile.act(next,page,"member",-1)&&!profile.open());
    assert(profile.gate(next,page)==3);
    assert(profile.act(next,page,"member",1));
    next.count=1;
    profile.sync(f,next,page);
    assert(!profile.open());
    assert(profile.act(next,page,"member",0)&&!profile.act(next,page,"turn",1));
    next.game=Game::X2;
    profile.sync(f,next,page);
    assert(!profile.open());
    next.count=2;
    assert(profile.gate(next,page)==2);
    assert(profile.act(next,page,"member",1));
    auto dress=next;
    dress.party[1].status="Gunner";
    profile.sync(next,dress,page);
    assert(profile.index==1);
    dress.party[0].name=dress.party[1].name;
    profile.sync(next,dress,page);
    assert(!profile.open());
    puts("Party member selection, paging, gear refresh and substitutions passed");
}
