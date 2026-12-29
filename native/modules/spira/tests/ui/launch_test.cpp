#include "ui/view.h"
#include <cassert>
#include <cstdio>

using namespace spira;
using namespace spira::ui;

int main(){
    Journal j;
    View view;
    EdenDsmodHostApi host{};
    host.read_romfs=[](void*,const char*,uint64_t,void*,size_t)->size_t{
        assert(false && "Launch must work before either game is mounted");
        return 0;
    };
    assert(j.launcher());
    const auto initial=view.paint(j,&host).pixels;
    for(auto game:{Game::X,Game::X2}){
        // Toggling the preference must leave the scenery and both guides still.
        j.reduced_motion=true;
        const auto& off=view.paint(j,&host).pixels;
        assert(off!=initial);
        for(int y=0;y<H;y++)for(int x=0;x<W;x++){
            const int at=y*W+x;
            assert((off[at]>>24)==255);
            if(off[at]!=initial[at])assert(x>=430&&x<810&&y>=860&&y<952);
        }
        j.reduced_motion=false;
        assert(view.paint(j,&host).pixels==initial);
        // The backdrop buffer changes owners on both sides of this handoff.
        assert(j.act("browse",game==Game::X2));
        assert(view.paint(j).pixels!=initial);
        j.set_program(game);
        View fresh;
        assert(view.paint(j).pixels==fresh.paint(j).pixels);
        j.set_program(Game::Unknown);
        assert(j.launcher()&&view.paint(j,&host).pixels==initial);
    }
    std::puts("Launch returns cleanly from both games and only the setting changes on tap");
}
