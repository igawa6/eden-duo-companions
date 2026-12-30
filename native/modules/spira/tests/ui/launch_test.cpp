#include "ui/view.h"
#include <cassert>
#include <cstdio>

using namespace spira;
using namespace spira::ui;

int main(){
    static_assert(Launch::edge(0)==710&&Launch::edge(H-1)==530);
    int left=0;
    for(int y=0;y<H;y++){
        left+=Launch::edge(y);
        assert(Launch::edge(y)+Launch::edge(H-1-y)==W);
        for(int tilt:{-Launch::travel,0,Launch::travel}){
            int x=Launch::edge(y,tilt);
            assert(Launch::side(x-1,y,tilt)==1&&Launch::side(x,y,tilt)==2);
            assert(Launch::side(206,y,tilt)==1&&Launch::side(919,y,tilt)==2);
        }
    }
    assert(left==W*H/2&&!Launch::side(-1,40)&&!Launch::side(W,H));
    static_assert(icons::scenes==6);
    icons::Clip clip;
    clip.first=210;clip.span=107;
    assert(clip.length()==108);
    for(int i=0;i<clip.length();++i)assert(clip.target(i)==clip.first+i);
    // Neither a held finger nor pad focus is necessary. Changing focus
    // must not restart the films or tie one side's clock to the other.
    Launch focus;
    focus.tick(0,0,false);
    assert(focus.playing&&focus.shot==-1&&!focus.shift);
    for(int n=0;n<560;n++){
        int side=(n/30)%3;
        focus.tick(side,Launch::lead_ms+(n*1001+29)/30,false);
        assert(focus.shot==n&&focus.playing);
        if(n%30>=8)assert(focus.shift==(side==1?86:side==2?-86:0));
    }
    for(int side:{1,2}){
        // On the Thor, 42 module ticks could draw the whole transition
        // during an interval in which neither surface was presenting.
        Launch paused;
        paused.tick(0,0,false,30.);
        paused.choose(side,1000);
        for(int at=1000;at<3130;at+=16)paused.advance(at,0.);
        assert(paused.opening==1&&!paused.shift);
        paused.advance(3140,14.);
        assert(paused.opening>1&&paused.opening<33);
        for(int at=3160;at<=3600;at+=20)paused.advance(at,30.);
        assert(paused.shift==(side==1?158:-158));
        assert(paused.opening>Launch::expand_ms);
        const auto saved=paused.opening;
        for(int at=3620;at<=3850;at+=20)paused.advance(at,30.,saved);
        assert(paused.opening==saved+67);
        for(int at=3860;at<=4150;at+=20)paused.advance(at,30.);
        assert(!paused.opening);
        // Missing telemetry and devices that only report zero run normally.
        for(double fps:{-1.,0.}){
            Launch absent;
            absent.tick(0,0,false,fps);
            absent.choose(side,100);
            for(int t=0;t<=Launch::total_ms;t+=10)absent.advance(100+t,fps);
            assert(!absent.opening);
        }
        Launch stale;
        stale.tick(0,0,false,30.);
        stale.choose(side,200);
        for(int t=0;t<Launch::max_pause_ms+800;t+=20)stale.advance(200+t,0.);
        assert(!stale.opening);
        Launch suspended;
        suspended.choose(side,0);
        suspended.advance(2000);
        assert(suspended.opening>0&&suspended.opening<100);
        suspended.advance(6000);
        assert(!suspended.opening);
        Launch loop;
        loop.tick(3-side,0,false);
        loop.tick(3-side,3700,false);
        int initial=loop.shift;
        loop.choose(side,3800);
        // The program that actually loaded wins, even from opposite focus.
        assert(loop.focus==side&&loop.opening&&!loop.playing);
        for(int t=0;t<Launch::total_ms-1;t++){
            loop.advance(3800+t);
            assert(loop.opening&&loop.shift>=-158&&loop.shift<=158);
            assert(side==1?loop.shift>=initial:loop.shift<=initial);
            initial=loop.shift;
            if(t>=Launch::expand_ms)assert(loop.shift==(side==1?158:-158));
        }
        loop.advance(3800+Launch::total_ms);
        assert(!loop.opening&&!loop.playing);
        loop.tick(side,5000,true);
        auto prev=loop;
        loop.tick(side,80000,true);
        assert(!prev.changed(loop)&&loop.shot==-1&&!loop.playing);
        loop.tick(side,80001,false);
        assert(loop.shot==-1&&loop.playing);
    }
    focus.tick(0,60000,true);
    assert(!focus.shift&&!focus.playing&&focus.shot==-1);
    Journal j;
    View view;
    EdenDsmodHostApi host{};
    int reads=0;
    host.userdata=&reads;
    host.read_romfs=[](void* p,const char* path,uint64_t,void*,size_t)->size_t{
        assert(!std::strcmp(path,"data/metamenu.vbf"));
        ++*static_cast<int*>(p);
        return 0;
    };
    // Substitute solid-color video frames so overlap timing and a
    // delayed incoming stream can be tested without any game media.
    struct Frames:icons::Decoder{
        int waits=0;
        bool frame(icons::Clip&,int t,icons::Photo& out)override{
            if(waits>0){--waits;pending=true;return false;}
            pending=false;
            out.resize(1,1);out.pixels[0]=t+1;
            return true;
        }
    };
    for(int side=0;side<2;side++){
        Reel reel;
        for(int k=0;k<2;k++){
            auto& film=reel.film[k];
            film.selection=side*icons::scenes+k;
            film.clip.span=107;
            film.length=film.clip.length();
            auto decoder=std::make_unique<Frames>();
            decoder->waits=k?16:0;
            film.decoder=std::move(decoder);
        }
        int mix=0,blended=0;
        for(int t=0;t<130;t++){
            auto f=reel.show(&host,side,t);
            assert(f.picture&&f.picture->pixels[0]);
            if(f.behind){
                assert(f.opacity>mix&&f.opacity<255);
                assert(f.behind->pixels[0]>f.picture->pixels[0]);
                mix=f.opacity;++blended;
            }
            if(t>=Launch::overlap&&!f.behind)assert(f.opacity==255);
        }
        assert(blended==Launch::overlap-1&&reel.current()==1&&!reads);
        Reel unavailable;
        assert(!unavailable.show(&host,side,0).picture&&unavailable.exhausted&&!reads);
        assert(unavailable.current()==-1&&!unavailable.freeze().picture);
        // Handing off in the middle of a dissolve must keep the same two
        // pictures and their exact blend, without keeping the codecs alive.
        Reel handoff;
        for(int k=0;k<2;k++){
            auto& film=handoff.film[k];
            film.selection=side*icons::scenes+k;
            film.clip.span=35;
            film.length=film.clip.length();
            film.decoder=std::make_unique<Frames>();
        }
        for(int t=0;t<25;t++)handoff.show(&host,side,t);
        auto before=handoff.show(&host,side,25);
        assert(before.picture&&before.behind&&before.opacity<255);
        for(int i=0;i<3;i++){
            auto held=handoff.freeze();
            assert(before.picture==held.picture&&before.behind==held.behind);
            assert(held.opacity==before.opacity&&!handoff.film[0].decoder&&!handoff.film[1].decoder);
            assert(*held.picture&&*held.behind);
        }
    }
    assert(j.launcher());
    const auto initial=view.paint(j).pixels;
    assert(view.paint(j,&host).pixels==initial&&reads==1);
    for(auto game:{Game::X,Game::X2}){
        j.reduced_motion=true;
        const auto off=view.paint(j,&host).pixels;
        assert(off==initial); // Home owns the motion switch, the launcher has two targets.
        for(auto pixel:off)assert((pixel>>24)==255);
        const int side=game==Game::X?1:2;
        j.launch.tick(side,0,true);
        const auto selected=view.paint(j,&host).pixels;
        assert(selected!=off&&selected!=initial);
        auto prev=j.launch;
        j.launch.tick(side,1500,true);
        assert(!prev.changed(j.launch)&&!j.launch.playing);
        assert(view.paint(j,&host).pixels==selected);
        auto saturation=[&](int start){
            int n=0;
            for(int y=140;y<680;y+=3)for(int x=start;x<start+240;x+=3){
                auto p=selected[y*W+x];
                int r=p&255,g=(p>>8)&255,b=(p>>16)&255;
                n+=std::max({r,g,b})-std::min({r,g,b});
            }
            return n;
        };
        assert(saturation(side==1?50:945)>2*saturation(side==1?945:50));
        j.launch.tick(0,1600,true);
        j.reduced_motion=false;
        assert(view.paint(j,&host).pixels==initial);
        assert(j.act("browse",game==Game::X2));
        assert(view.paint(j).pixels!=initial);
        j.set_program(game);
        View fresh;
        assert(view.paint(j).pixels==fresh.paint(j).pixels);
        j.set_program(Game::Unknown);
        assert(j.launcher()&&view.paint(j,&host).pixels==initial);
    }
    std::puts("Even split, dual reels, late crossfades, still mode, fallback and both handoffs passed");
}
