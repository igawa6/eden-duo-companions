#include "launch.h"

namespace spira::ui {
namespace {
constexpr int sea=699;
constexpr int art_height=734;
constexpr Color ice=0xabefff,rose=0xffc5dd;

// Map a fixed point in each photograph to the heart of its panel. Receding
// moves the image outwards rather than letting a face slide under the seam.
struct Crop {
    const icons::Photo& photo;
    int left,step;
    Crop(const icons::Photo& p,int game,int lift):photo(p){
        int width=888+std::max(0,lift)*32/Launch::travel;
        step=std::min((p.width-1)*65536/width,(p.height-1)*65536/art_height);
        int anchor=(game?930:310)+lift*(game?-1:1)/3;
        int center=p.center?p.center:(game?p.width*60/100:p.width*42/100);
        int start=game?W-888:0;
        left=std::clamp(center*65536-anchor*step,-start*step,
                        (p.width-1)*65536-(start+888)*step);
    }
    // Movies are already 720p. A native-size crop preserves detail and
    // lets the steady part of the image go directly to the output row.
    const Color* movie(int y,int game,int lift)const{
        if(photo.width!=1280||photo.height!=720)return nullptr;
        const int anchor=(game?930:310)+lift*(game?-1:1)/3;
        const int start=game?W-888:0;
        const int offset=std::clamp(photo.center-anchor,-start,1280-start-888);
        return photo.pixels.data()+(y+10)*1280+offset;
    }
    Color sample(int x,int y)const{
        int u=left+step*x,v=step*y;
        auto* a=photo.pixels.data()+(v>>16)*photo.width+(u>>16);
        auto* b=a+photo.width;
        int f=(u>>8)&255;
        return blend(blend(a[0],a[1],f),blend(b[0],b[1],f),(v>>8)&255);
    }
};
Color tone(Color p,int strength,Color shade){
    // Source pixels are RGBA, i.e. R in the low byte on the target.
    unsigned luma=((p&255)*54+((p>>8)&255)*183+((p>>16)&255)*19)>>8;
    Color silver=blend(shade,0xe2ecf9,luma*207/255);
    return strength==255?p:blend(silver,p,strength);
}
void picture(Canvas& c,int game,const icons::Photo& cover,const FilmFrame& frame,const Launch& page){
    const int lift=page.shift*(game?-1:1);
    const int weight=limit(255+std::min(0,lift)*237/Launch::travel);
    const Color deep=pixel(game?0x281436:0x071c3c);
    const Color shade=pixel(game?0x1a1526:0x081d29);
    Crop crop(frame.picture?*frame.picture:cover,game,lift);
    Crop under(frame.behind?*frame.behind:cover,game,lift);
    for(int y=0;y<sea;y++){
        const int line=Launch::edge(y,page.shift);
        const int begin=game?line:0,end=game?W:line;
        const int fade=std::max({0,(119-y)*58/119,(y-sea+115)*100/115});
        const Color veil=y<220?pixel(0x05142d):deep;
        const auto* src=crop.movie(y,game,lift);
        const auto* prev=under.movie(y,game,lift);
        auto* dst=c.pixels.data()+y*W;
        if(src&&frame.opacity==255&&weight==255&&!fade){
            std::copy(src+begin,src+end,dst+begin);
        }else for(int x=begin;x<end;x++){
            Color sample=src?src[x]:crop.sample(x,y);
            if(frame.opacity<255)
                sample=blend(prev?prev[x]:under.sample(x,y),sample,frame.opacity);
            sample=tone(sample,weight,shade);
            dst[x]=0xff000000u|(fade?blend(sample,veil,fade):sample);
        }
        for(int x=std::max(begin,line-62);x<std::min(end,line+63);x++){
            const int amount=(63-std::abs(x-line))*(lift<0?129:66)/63;
            dst[x]=0xff000000u|blend(dst[x],pixel(0x080c22),amount);
        }
    }
}
void glass(Canvas& c,int game,bool title,const Launch& page){
    const int lift=page.shift*(game?-1:1);
    const int weight=limit(157+lift*(lift<0?152:98)/Launch::travel);
    const Color water=game?0x71345c:0x065478;
    const Color deep=game?0x281436:0x071c3c;
    const Color shade=pixel(game?0x1a1526:0x081d29);
    const Color accent=game?rose:ice;
    for(int y=sea;y<H;y++){
        const int line=Launch::edge(y,page.shift);
        const int begin=game?line:0,end=game?W:line;
        Color ground=blend(water,deep,limit(44+(y-sea)*190/(H-sea)));
        Color band=tone(pixel(ground),weight,shade);
        if(title){
            const int glow=limit(248-std::abs(y-889)*2/3);
            auto pearl=blend(game?0xd6c5dd:0xabcee7,0xfffefe,glow);
            const int amount=limit(222+lift*33/Launch::travel+glow/9);
            band=blend(band,pixel(pearl),amount);
        }
        auto* dst=c.pixels.data()+y*W;
        std::fill(dst+begin,dst+end,band|0xff000000u);
        for(int x=std::max(begin,line-62);x<std::min(end,line+63);x++)
            dst[x]=0xff000000u|blend(band,pixel(0x080c22),(63-std::abs(x-line))*(lift<0?129:66)/63);
    }
    const int edge=Launch::edge(sea,page.shift);
    int l=game?edge:0,r=game?W:edge;
    c.fill(l,sea,r-l,2,title?white:accent,202);
    c.fill(l,sea+6,r-l,1,accent,51);
    // Faint arcs on the glass, different centres for the two halves.
    int origin=game?W+28:-44;
    for(int r0:{196,207,217,288,291,347}){
        c.arc(origin,1100,r0,r0,game?201:273,game?266:337,r0==207?2:1,title?white:accent,title?124:38);
    }
}
void divider(Canvas& c,const Launch& page){
    const float top=Launch::edge(0,page.shift),bottom=Launch::edge(H-1,page.shift);
    for(int i=-10;i<=10;i++){
        c.line(top+i,0,bottom+i,H,1.5f,0x0c1631,100);
    }
    for(int d:{-1,1}){
        c.line(top+9*d,0,bottom+9*d,H,1.8f,d>0?rose:ice,175);
    }
    c.line(top,0,bottom,H,3.f,white,231);
}
void caption(Canvas& c,int game,const Launch& page,const icons::Photo& logo){
    const int lift=page.shift*(game?-1:1);
    const int mid=(Launch::edge(888,page.shift)+(game?W:0))/2;
    if(!logo){
        const Color text=lift<0?0xe0e5ee:white;
        c.type(strong36,mid,807,"FINAL FANTASY",text,Center,5);
        c.type(title174,mid,980,game?"X-2":"X",text,Center,-7);
        return;
    }
    // Preserve the markings, letter edges and the thin remaster strip
    // when the panel contracts. Filter premultiplied pixels, then apply tint.
    const int w=game?447+lift*40/Launch::travel:400+lift*70/Launch::travel;
    const int h=w*logo.height/logo.width;
    const int x0=mid-w/2,y0=888-h/2;
    const int chroma=std::clamp(217+lift*(lift<0?198:38)/Launch::travel,0,255);
    for(int y=0;y<h;y++){
        const auto y1=(4*y+1)*logo.height/(4*h);
        const auto y2=(4*y+3)*logo.height/(4*h);
        auto a=logo.pixels.data()+y1*logo.width;
        auto b=logo.pixels.data()+y2*logo.width;
        for(int x=0;x<w;x++){
            int l=(4*x+1)*logo.width/(4*w),r=(4*x+3)*logo.width/(4*w);
            const auto avg=[&](int k){
                return (((a[l]>>k)&255)+((a[r]>>k)&255)+
                        ((b[l]>>k)&255)+((b[r]>>k)&255)+2)/4;
            };
            const unsigned alpha=avg(24);
            if(!alpha)continue;
            auto& dst=c.pixels[(y+y0)*W+x0+x];
            const auto over=[&](int k){
                return std::min(255u,avg(k)+(((dst>>k)&255)*(255-alpha)+127)/255);
            };
            unsigned p=over(0)|(over(8)<<8)|(over(16)<<16);
            const unsigned grey=((p&255)*54+((p>>8)&255)*183+((p>>16)&255)*19)>>8;
            dst=0xff000000u|blend(grey*0x10101u,p,chroma);
        }
    }
}
} // namespace

FilmFrame Reel::freeze(){
    // The game is loading. Keep just the visible pictures for the panel
    // expansion, even halfway through a blend. Release codec buffers now,
    // before loading the new Home artwork on the same worker.
    for(auto& movie:film){
        movie.decoder.reset();
        movie.clip={};
    }
    auto& a=film[track].still;
    auto& b=film[1-track].still;
    if(!a||exhausted)return {};
    if(overlap>=0&&b)return {&b,&a,opacity};
    b={};
    return {&a,nullptr,opacity};
}

FilmFrame Reel::show(const EdenDsmodHostApi* host,int game,int64_t frame){
    if(exhausted||frame<0)return {};
    // Skip missing local files independently. Keep the last good frame
    // on screen while the upcoming clip is being prepared.
    const auto play=[&](int slot,int choice,int position){
        auto& movie=film[slot];
        for(int skip=0;skip<icons::scenes;skip++){
            int scene=(choice+skip)%icons::scenes;
            if(missing[scene])continue;
            auto* p=movie.show(host,game,scene,position,2*game+slot);
            if(movie.playback!=icons::Playback::Missing)return p;
            missing[scene]=true;
        }
        exhausted=true;
        return static_cast<const icons::Photo*>(nullptr);
    };
    auto& live=film[track];
    const int t=started<0?0:int(std::clamp<int64_t>(frame-started,0,live.length-1));
    const int choice=std::max(0,current());
    auto* a=play(track,choice,t);
    if(!a)return {};
    if(started<0)started=frame;
    opacity=Launch::ease(t+1,Launch::overlap);
    FilmFrame result{a,nullptr,opacity};
    const int remain=live.length-t;
    if(remain>Launch::overlap+10)return result;
    const int blend=overlap<0?0:int(std::min<int64_t>(frame-overlap,Launch::overlap));
    const auto* b=play(1-track,(current()+1)%icons::scenes,blend);
    if(!b||remain>Launch::overlap)return result;
    if(overlap<0)overlap=frame;
    if(blend>=Launch::overlap-1){
        live={};
        track=1-track;
        started=overlap;
        overlap=-1;
        opacity=255;
        return {b,nullptr,opacity};
    }
    opacity=Launch::ease(blend+1,Launch::overlap);
    return {b,a,opacity};
}

void LaunchArt::draw(Canvas& c,Canvas& scratch,const EdenDsmodHostApi* host,
                     const Launch& page,bool reduced){
    const bool available=host&&host->read_romfs&&(!host->get_i64||
        host->get_i64(host->userdata,"__source:romfs",-1)!=0);
    const bool expansion=available&&(!host->get_i64||
        host->get_i64(host->userdata,"__source:aoc",-1)!=0);
    if(available&&(!tried||(!mounted&&last_focus!=page.focus))){
        tried=true;
        mounted=icons::splash(*host,covers);
        if(mounted&&!logos[0])icons::title_art(*host,false,logos[0]);
        caption_shift=10000;
    }
    if(mounted&&expansion&&!addon){
        addon=true;
        icons::title_art(*host,true,logos[1]);
        caption_shift=10000;
    }
    if(!covers[0])landscape(scratch,covers);
    if(reduced||page.shot<last_frame){
        for(auto& reel:reels)reel={};
    }
    last_frame=page.shot;
    last_focus=page.focus;
    bool any=false,waiting=false;
    for(int i=0;i<2;i++){
        FilmFrame frame;
        // The English collection stores both video directories in the
        // base game. Only the X-2 title texture needs the add-on archive.
        if(page.opening){
            frame=reels[i].freeze();
        }else if(!reduced&&page.shot>=0&&available){
            frame=reels[i].show(host,i,page.shot);
            any|=frame.picture!=nullptr;
            waiting|=!reels[i].exhausted;
        }
        picture(c,i,covers[i],frame,page);
    }
    status=page.shot<0?icons::Playback::Idle:any?icons::Playback::Showing:
           waiting?icons::Playback::Waiting:icons::Playback::Missing;
    // Nothing below the horizon changes while the two films advance.
    if(caption_shift!=page.shift){
        for(int i=0;i<2;i++)glass(scratch,i,bool(logos[i]),page);
        for(int i=0;i<2;i++)caption(scratch,i,page,logos[i]);
        caption_shift=page.shift;
    }
    std::copy(scratch.pixels.begin()+W*sea,scratch.pixels.end(),c.pixels.begin()+W*sea);
    divider(c,page);
}
} // namespace spira::ui
