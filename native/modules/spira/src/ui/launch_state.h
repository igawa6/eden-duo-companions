#pragma once
#include <algorithm>
#include <cstdint>

namespace spira::ui {
// One boundary for artwork, touch and desktop focus. Round to the nearest
// column so opposite rows add to one full width when the panels are idle.
struct Launch {
    // Match the 30000/1001 video track. Even the shortest shot has
    // distinct incoming and outgoing fades at this cadence.
    static constexpr int travel=86, duration=250, overlap=17;
    static constexpr int lead_ms=320, expand_ms=410, dissolve_ms=280;
    static constexpr int total_ms=expand_ms+dissolve_ms, max_pause_ms=3000;
    int focus=0;                   // 0 at rest, 1 X, 2 X-2
    int shift=0, from=0;
    int64_t start=0, born=-1, shot=-1;
    int opening=0;                 // visible time during the handoff
    int64_t last_step=0;
    bool game_clock=false;
    bool playing=false,quiet=false,blocked=false;
    static constexpr int edge(int y,int offset=0){return 710-(y+3)/6+offset;}
    static constexpr int side(int x,int y,int offset=0){
        return unsigned(x)>=1240||unsigned(y)>=1080?0:x<edge(y,offset)?1:2;
    }
    static constexpr int ease(int t,int span){
        int64_t x=std::clamp(t,0,span);
        return int(255*x*x*(3*span-2*x)/(int64_t(span)*span*span));
    }
    void tick(int next,int64_t ms,bool still,double game_fps=-1){
        // Both reels have their own playheads. Moving the pointer or pad
        // changes only the emphasis and never seeks a playing stream.
        if(game_fps>0)game_clock=true;
        if(born<0||ms<born||quiet!=still){
            born=ms;quiet=still;blocked=false;shot=-1;
        }
        if(focus!=next){
            focus=next;from=shift;start=ms;blocked=false;
        }
        const int goal=focus==1?travel:focus==2?-travel:0;
        const int t=still?duration:int(std::clamp<int64_t>(ms-start,0,duration));
        shift=goal+(from-goal)*(255-ease(t,duration))/255;
        if(!still&&!blocked&&ms-born>=lead_ms)shot=(ms-born-lead_ms)*30/1001;
        playing=!still&&(!blocked||shift!=goal);
    }
    void choose(int side,int64_t ms){
        focus=side;from=shift;start=last_step=ms;opening=1;playing=false;
    }
    void advance(int64_t ms,double game_fps=-1,int drawn=-1){
        if(!opening)return;
        // Eden can keep ticking and draining images for two seconds while
        // neither display presents during a program swap. Only trust zero
        // after seeing a live counter. A stale reading must not block Home.
        const auto delta=ms-last_step;
        last_step=ms;
        if(ms-start>=max_pause_ms+2*total_ms){*this={};return;}
        if(game_clock&&game_fps==0&&ms-start<max_pause_ms)return;
        // Some hosts pause ticks too. Keep at most two movie frames ahead
        // of the last paint while the image worker prepares the Home art.
        const int limit=drawn>0?std::min(total_ms,drawn+67):total_ms;
        opening=std::min(limit,opening+int(std::clamp<int64_t>(delta,0,67)));
        const int goal=focus==1?158:-158;
        shift=goal+(from-goal)*(255-ease(opening,expand_ms))/255;
        if(opening==total_ms)*this={};
    }
    bool changed(const Launch& other)const{
        return focus!=other.focus||shift!=other.shift||shot!=other.shot||
               quiet!=other.quiet||opening!=other.opening;
    }
};
}
