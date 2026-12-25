#pragma once
#include "canvas.h"

namespace spira::ui {
struct Palette {
    Color sky, horizon, field, abyss, edge, mist, bloom, dusk, hot, spark;
    static Palette for_game(bool x2) {
        if (x2) return {0x261246,0x8d4888,0x42236b,0x1b0d37,0xe4a9fa,0xffdeef,0x9b2e75,0x672c9f,0xff80b5,0xffc18d};
        return {0x101446,0x397eb7,0x343179,0x161443,0xa2d8fb,0xd6f2ff,0x493795,0x345ca0,0x68f5df,0x84d6ff};
    }
};
void backdrop(Canvas&,bool);
void crest(Canvas&,int,int,float,Color,int=255);
void orb(Canvas&,int,int,int,Color);
void emblem(Canvas&,int,int,int,int,Color,int=255);
void arrow(Canvas&,int,int,int,int,Color=gold);
void badge(Canvas&,int,int,Color);
void panel(Canvas&,const Palette&,int,int,int,int,bool=false,bool=false);
void bar(Canvas&,int,int,int,int,float,Color);
} // namespace spira::ui
