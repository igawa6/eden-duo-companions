#include "ui/status.h"
#include <cassert>
#include <cstdio>

using namespace spira;
using namespace spira::ui;

int main(){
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
