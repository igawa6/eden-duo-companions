#pragma once
#include "canvas.h"
#include "dsmod_module_abi.h"

namespace spira::ui {
// X's nameplate and numeric field. The join begins at the absolute x
// coordinate seam and shifts by slope pixels from top to bottom.
void formation_strip(Canvas&,int x,int y,int w,int h,int seam,int slope,bool reserve=false);

struct Palette {
    Color sky, horizon, field, abyss, edge, mist, bloom, dusk, hot, spark;
    bool sequel=false;
    static Palette for_game(bool x2) {
        if (x2) return {0x2c3449,0x797876,0x353639,0x13151d,0xded1a5,0xfff7d9,0x78603d,0x4f4e49,0xffca78,0xffe4a4,true};
        return {0x333354,0x656b92,0x313562,0x141537,0xc0d7f3,0xe6eeff,0x535385,0x444979,0x95f2d0,0xb5c7ff};
    }
};
void backdrop(Canvas&,bool,bool=false,const EdenDsmodHostApi* = nullptr);
void crest(Canvas&,int,int,float,Color,int=255);
void orb(Canvas&,int,int,int,Color);
void emblem(Canvas&,int,int,int,int,Color,int=255);
void arrow(Canvas&,int,int,int,int,Color=gold);
void badge(Canvas&,int,int,Color);
void stone(Canvas&,int,int,int,int,bool=false);
void quill(Canvas&,int,int,int,bool compact=false);
void panel(Canvas&,const Palette&,int,int,int,int,bool=false,bool=false);
void window(Canvas&,const Palette&,int,int,int,int);
void rail(Canvas&,const Palette&,int,int,int);
void bar(Canvas&,int,int,int,int,float,Color);
} // namespace spira::ui
