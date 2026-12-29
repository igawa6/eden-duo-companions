#include "ui/motion.h"
#include <cassert>
#include <cstdio>

using namespace spira;
using namespace spira::ui;

int main(){
    View view;
    // Switching games without a mounted texture must replace every pixel.
    Canvas reused, fresh;
    backdrop(reused,false);
    backdrop(reused,true);
    backdrop(fresh,true);
    assert(reused.pixels==fresh.pixels);
    backdrop(reused,false);
    assert(reused.pixels!=fresh.pixels);
    backdrop(fresh,false);
    assert(reused.pixels==fresh.pixels);
    static_assert(Motion::duration==150 && Motion::height==12 && Motion::inset==9);
    Motion effect;
    uint64_t id=0;
    Journal collection;
    assert(effect.frame(view,collection,nullptr,++id,0).pixels==view.last().pixels);
    for(bool sequel:{false,true}){
        Journal page;
        assert(page.act("browse",sequel));
        for(int tab=0;tab<=5;++tab){
            assert(page.act("tab",tab));
            const auto still=view.paint(page).pixels;
            ++id;
            const int left=W*tab_index(page.tab)/6;
            const int right=W*(tab_index(page.tab)+1)/6;
            const int y=sequel?971:977;
            const auto first=effect.frame(view,page,nullptr,id,0).pixels;
            int previous=0,growth=W;
            for(int phase=0;phase<Motion::end;++phase){
                const auto& mid=effect.frame(view,page,nullptr,id,phase).pixels;
                int low=W,high=-1;
                for(int i=0;i<W*H;++i){
                    assert((mid[i]>>24)==255);
                    if(mid[i]==still[i])continue;
                    assert(i/W>=y&&i/W<y+12&&i%W>=left+9&&i%W<right-9);
                    low=std::min(low,i%W);
                    high=std::max(high,i%W);
                }
                if(sequel)assert(std::abs(low+high+1-left-right)<=1);
                else assert(low==left+9);
                const int span=high-low+1;
                assert(span>previous&&span-previous<growth);
                growth=span-previous;
                previous=span;
            }
            assert(previous==right-left-18);
            // A late refresh can skip frames or request an earlier image.
            assert(effect.frame(view,page,nullptr,id,0).pixels==first);
            assert(effect.frame(view,page,nullptr,id,Motion::end).pixels==still);
            assert(effect.frame(view,page,nullptr,id,-1).pixels==still);
            page.reduced_motion=true;
            const auto disabled=view.paint(page).pixels;
            assert(effect.frame(view,page,nullptr,++id,0).pixels==disabled);
            page.reduced_motion=false;
        }
    }
    puts("All twelve tab edges ease once, stay in bounds and settle exactly with motion on or off");
}
