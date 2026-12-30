#pragma once
#include "canvas.h"
#include "launch_state.h"
#include "icons/cinema.h"

namespace spira::ui {
struct FilmFrame {
    const icons::Photo* picture=nullptr;
    const icons::Photo* behind=nullptr;
    int opacity=255;
};

// Each panel cues its own successor. A late or absent clip can never
// rewind the other panel or make it wait for a decoder to start.
struct Reel {
    icons::Movie film[2];
    int track=0,opacity=255;
    int64_t started=-1,overlap=-1;
    bool missing[icons::scenes]{};
    bool exhausted=false;
    FilmFrame show(const EdenDsmodHostApi*,int game,int64_t frame);
    FilmFrame freeze();
    int current()const{return exhausted?-1:film[track].selection%icons::scenes;}
};

// Artwork belongs to the host's asset worker. Only the small Launch
// value crosses from the sample thread.
struct LaunchArt {
    icons::Covers covers,logos;
    Reel reels[2];
    icons::Playback status=icons::Playback::Idle;
    bool tried=false,mounted=false,addon=false;
    int last_focus=0,caption_shift=10000;
    int64_t last_frame=-1;
    void draw(Canvas&,Canvas& scratch,const EdenDsmodHostApi*,const Launch&,bool reduced);
};
void landscape(Canvas&,icons::Covers&);
}
