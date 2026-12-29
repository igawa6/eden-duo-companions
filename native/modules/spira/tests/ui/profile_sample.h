#pragma once

#include "x/progress.h"

namespace spira::demo {
// Invented readings for the interactive preview and offline gallery only.
// The archive loader still supplies the threshold, exactly as on Android.
inline x::Progress example(unsigned hero) {
    x::Progress g;
    g.hero=uint8_t(hero);
    g.levels=int8_t(4+hero);
    g.spent=uint8_t(6+hero);
    g.total=382+hero*148;
    g.carried=49+hero*13;
    g.stats={18,13,8,9,22,17,16,14};
    if(hero==1)g.stats={8,10,26,23,19,18,12,13};
    if(hero==2)g.stats={27,21,6,11,9,16,8,10};
    if(hero==4)g.stats={17,15,13,9,15,16,14,31};
    if(hero==5)g.stats={7,10,25,26,10,16,27,6};
    g.drive=hero==1?3:hero==2?0:2;
    g.learned=(1u<<g.drive)|(1u<<2)|(1u<<13);
    if(!hero)g.learned|=1;
    for(unsigned i=0;i<g.remaining.size();++i)
        if(!g.has_mode(i))g.remaining[i]=uint16_t(1+(7*i+5*hero)%48);
    return g;
}
} // namespace spira::demo
