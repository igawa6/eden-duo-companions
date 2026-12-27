#include "ui/motion.h"
#include <cassert>
#include <cstdio>

using namespace spira;
using namespace spira::ui;

int main(){
    View view;
    Motion effect;
    uint64_t id=0;
    for(bool sequel:{false,true}){
        Journal page;
        assert(page.act("browse",sequel));
        for(int tab=0;tab<=5;++tab){
            assert(page.act("tab",tab));
            const auto still=view.paint(page).pixels;
            ++id;
            auto first=effect.frame(view,page,nullptr,id,0).pixels;
            assert(first!=still);
            for(int phase=1;phase<Motion::end;++phase){
                auto& mid=effect.frame(view,page,nullptr,id,phase).pixels;
                assert(mid!=first&&mid!=still);
                for(int i=0;i<W*H;++i){
                    assert((mid[i]>>24)==255);
                    if(mid[i]!=still[i])assert(i/W>=957&&i%W>=W*tab_index(page.tab)/6&&
                                              i%W<W*(tab_index(page.tab)+1)/6);
                }
            }
            assert(effect.frame(view,page,nullptr,id,Motion::end).pixels==still);
            page.reduced_motion=true;
            const auto disabled=view.paint(page).pixels;
            assert(effect.frame(view,page,nullptr,++id,0).pixels==disabled);
            page.reduced_motion=false;
        }
    }
    puts("Both light passes settle exactly, keep alpha and respect reduced motion");
}
