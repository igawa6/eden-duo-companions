#include "ui/journal_icons.h"
#include <cassert>
#include <cstdio>
#include <set>

using namespace spira::ui;

int main(){
    Canvas canvas;
    for(bool game:{false,true}){
        std::set<std::vector<uint32_t>> shapes;
        for(int i=-1;i<8;++i){
            int x=100+(i+1)*80,y=game?230:130;
            journal_icon(canvas,x,y,26,game,i,gold);
            std::vector<uint32_t> sample;
            int count=0;
            for(int v=-35;v<=35;++v)for(int u=-35;u<=35;++u){
                auto pixel_color=canvas.pixels[(y+v)*W+x+u];
                assert((pixel_color>>24)==255);
                if(pixel_color!=pixel(0)){
                    assert(u*u+v*v<35*35);
                    count++;
                }
                sample.push_back(pixel_color);
            }
            assert(count>200);
            assert(shapes.insert(sample).second);
        }
    }
    const auto old=canvas.pixels;
    for(int i:{-2,8})journal_icon(canvas,50,50,26,false,i,gold);
    journal_icon(canvas,50,50,0,false,0,gold);
    assert(old==canvas.pixels);
    puts("Journal icons are distinct and fit the progress rings in both games");
}
