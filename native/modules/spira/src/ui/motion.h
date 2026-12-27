#pragma once
#include "view.h"

namespace spira::ui {
// A short light pass over the destination. No old text or portraits cross
// games, and the controls are in their final positions from the first frame.
struct Motion {
    static constexpr int end=5;
    static constexpr int interval=30;
    Canvas light;
    uint64_t cached=0;
    const Canvas& frame(View& view,const Journal& page,const EdenDsmodHostApi* host,
                        uint64_t content,int phase){
        // Reuse one completed page across all the light passes. A newer
        // snapshot, including an HP change, replaces the base immediately.
        if(!cached||content!=cached){
            view.paint(page,host);
            cached=content;
        }
        const Canvas& base=view.last();
        if(phase>=end||page.reduced_motion)return base;
        light.pixels=base.pixels;
        // Only the selected command receives a small travelling highlight.
        const int x=W*tab_index(page.tab)/6;
        const int y=page.x2?972:978;
        const int center=x+32+phase*35;
        const Color hue=page.x2?0xffb0d0:0x8cdcff;
        light.disc(center,y+7,16,hue,86,true);
        light.hgrad(center-29,y,29,2,hue,white,0,199);
        light.hgrad(center,y,29,2,white,hue,199,0);
        light.sparkle(center,y,6,white,169);
        return light;
    }
};
}
