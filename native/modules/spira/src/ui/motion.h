#pragma once
#include "view.h"

namespace spira::ui {
// Reveal just the edge of the selected command. Keep the destination page
// readable and all touch targets in place from the first frame.
struct Motion {
    static constexpr int end=5;
    static constexpr int interval=30;
    Canvas light;
    static constexpr int duration=end*interval;
    static constexpr int height=12, inset=9;
    static constexpr int top(bool sequel){return sequel?971:977;}
    static constexpr int left(Tab tab){return W*tab_index(tab)/6;}
    static constexpr int width(Tab tab){return W*(tab_index(tab)+1)/6-left(tab);}
    uint64_t cached=0;
    bool prepared=false;
    const Canvas& frame(View& view,const Journal& page,const EdenDsmodHostApi* host,
                        uint64_t content,int phase){
        // Reuse one completed page across all the light passes. A newer
        // snapshot, including an HP change, replaces the base immediately.
        if(!cached||content!=cached){
            view.paint(page,host);
            cached=content;
            prepared=false;
        }
        const Canvas& base=view.last();
        if(phase<0||phase>=end||page.reduced_motion||page.launcher())return base;
        const int x=left(page.tab),y=top(page.x2),w=width(page.tab);
        if(!prepared){
            light.pixels=base.pixels;
            prepared=true;
        }else{
            // A phase changes fewer than 2,500 pixels. Restore only those
            // rows, also when frames are skipped or delivered out of order.
            for(int row=y;row<y+height;row++){
                const int at=row*W+x;
                std::copy_n(base.pixels.data()+at,w,light.pixels.data()+at);
            }
        }
        // X opens from the cursor side like the option panels. X-2 opens
        // symmetrically from the center of its bevel. Ease out once.
        constexpr int strength[end]={135,191,150,82,36};
        const int remaining=end-phase-1;
        const int max_span=w-2*inset;
        const int span=max_span-(max_span*remaining*remaining+end*end/2)/(end*end);
        const int start=x+(page.x2?(w-span)/2:inset);
        const Color hue=page.x2?0xffe5a1:0xacdeff;
        light.fill(start,y,span,3,hue,strength[phase]);
        light.grad(start,y+3,span,height-3,hue,hue,strength[phase]*96/255,0);
        return light;
    }
};
}
