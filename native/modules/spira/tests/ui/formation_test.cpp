#include "ui/view.h"
#include <cassert>

using namespace spira;
using namespace spira::ui;

int main(){
    View view;
    Journal j;
    Frame f;
    f.game=Game::X;
    f.mode=Mode::Battle;
    f.count=3;
    f.party[0]={"Tidus",nullptr,99999,99999,999,999,83,true};
    f.party[1]={"Yuna",nullptr,123,456,30,40,0,true};
    f.party[2]={"Auron",nullptr,1,100,7,14,100,true};
    j.observe(f);
    EdenDsmodHostApi host{};
    host.get_i64=[](void*,const char*,int64_t)->int64_t{return 0;};
    host.read_romfs=[](void*,const char*,uint64_t,void*,size_t)->size_t{
        assert(false && "unmounted assets should not be requested");
        return 0;
    };
    const auto launcher=view.paint(Journal{},&host).pixels;
    for(auto game:{Game::X,Game::X2}){
        Journal waiting;
        waiting.set_program(game);
        waiting.act("tab",0);
        const auto& pixels=view.paint(waiting,&host).pixels;
        assert(pixels!=launcher);
        // Keep the space above the waiting text clear of the old bright crest.
        auto lettering=[&](int top,int bottom){
            for(int y=top;y<bottom;y++)for(int x=450;x<790;x++){
                const auto c=pixels[y*W+x];
                if((c&255)>170&&((c>>8)&255)>170&&((c>>16)&255)>170)return true;
            }
            return false;
        };
        assert(!lettering(210,340)&&lettering(350,420));
    }
    assert(view.paint(Journal{},&host).pixels==launcher);
    const auto original=view.paint(j,&host).pixels;
    assert(original==view.paint(j).pixels);
    // A change in one stat must not repaint the adjacent value or actor.
    for(int i=0;i<2;++i){
        Journal hit=j;
        auto next=f;
        if(i)next.party[0].mp=0;
        else next.party[0].hp=1;
        hit.observe(next);
        const auto& result=view.paint(hit).pixels;
        int changed=0;
        for(int y=0;y<H;++y)for(int x=0;x<W;++x){
            if(original[y*W+x]==result[y*W+x])continue;
            ++changed;
            assert(y>=253&&y<446);
            assert(x>=(i?860:530)&&x<(i?1197:860));
        }
        assert(changed>1000);
    }
    f.mode=Mode::Field;
    j.observe(f);
    assert(original!=view.paint(j).pixels);
}
