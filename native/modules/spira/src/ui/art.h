#pragma once
#include "canvas.h"

namespace spira::ui {
struct Palette {
    Color sky, horizon, field, abyss, edge, mist, bloom, dusk, hot, spark;
    static Palette for_game(bool x2) {
        if (x2) return {0x23134e,0xbc487b,0x442567,0x190e36,0xf2c3f6,0xffe7f6,0xac2569,0x652d84,0xff9aba,0xffd399};
        return {0x333354,0x656b92,0x313562,0x141537,0xc0d7f3,0xe6eeff,0x535385,0x444979,0x95f2d0,0xb5c7ff};
    }
};
void backdrop(Canvas&,bool,bool=false);
void crest(Canvas&,int,int,float,Color,int=255);
void orb(Canvas&,int,int,int,Color);
void emblem(Canvas&,int,int,int,int,Color,int=255);
void arrow(Canvas&,int,int,int,int,Color=gold);
void badge(Canvas&,int,int,Color);
void panel(Canvas&,const Palette&,int,int,int,int,bool=false,bool=false);
void window(Canvas&,const Palette&,int,int,int,int);
void rail(Canvas&,const Palette&,int,int,int);
void bar(Canvas&,int,int,int,int,float,Color);
} // namespace spira::ui
