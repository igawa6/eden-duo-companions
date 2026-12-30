#include "cinema.h"
#include <algorithm>
#include <cstring>

namespace spira::icons {
namespace {
// The frame numbers refer to the 30000/1001 video track. Each short
// window avoids story reveals, subtitles and title cards.
// Identify the exact releases checked locally. Never pick a random MP4.
struct Cue {const char* path;unsigned length;int first,center,span;};
#define X_VIDEO "FFX_Data/GameData/PS3Data/Video/"
#define X2_VIDEO "FFX-2_Data/GameData/PS3Data/Video/"
constexpr Cue cues[][scenes]={
    {{X_VIDEO "LCI_dual.mp4",49684385,215,716,95},   // the harbour
     {X_VIDEO "IYU_dual.mp4",69067800,1126,742,107},  // first meeting
     {X_VIDEO "PRO_dual.mp4",118415722,875,640,107}, // city lights
     {X_VIDEO "IWK_dual.mp4",16694985,198,635,106},  // the beach
     {X_VIDEO "OPN_dual.mp4",242539412,1608,660,99}, // the skyline
     {X_VIDEO "IRK_dual.mp4",27461885,388,656,103}}, // goggles at dusk
    {{X2_VIDEO "IYU_us.mp4",26916829,417,642,35},    // on deck after the sword passes
     {X2_VIDEO "LIV_us.mp4",359855107,581,633,107},  // a microphone in the rain
     {X2_VIDEO "OPN_us.mp4",306562958,198,646,107},  // Luca stadium
     {X2_VIDEO "OPN_us.mp4",306562958,3486,690,71},  // opening concert
     {X2_VIDEO "LIV_us.mp4",359855107,2820,652,58},  // looking up from the audience
     {X2_VIDEO "OPN_us.mp4",306562958,2141,631,45}}  // in the spotlight
};
#undef X_VIDEO
#undef X2_VIDEO

// This is a reader for the two known layouts, not a general media player.
// All offsets are checked within the parent box, including repeated tables.
struct Box {
    const uint8_t* p=nullptr;
    size_t size=0;
    unsigned word(size_t i)const{
        if(i>=size||size-i<4)return 0;
        return unsigned(p[i])<<24|p[i+1]<<16|p[i+2]<<8|p[i+3];
    }
    Box child(const char* key,size_t skip=0)const{
        for(size_t i=skip;i+8<=size;){
            unsigned n=word(i);
            if(n<8||n>size-i)return {};
            if(!std::memcmp(p+i+4,key,4))return {p+i+8,n-8};
            i+=n;
        }
        return {};
    }
    unsigned count(unsigned stride)const{
        if(size<8||word(0)!=0||word(4)>10000||size!=8+word(4)*stride)return 0;
        return word(4);
    }
};

bool avc(Box desc,Bytes& headers){
    auto entry=desc.child("avc1",8);
    // One 1280 x 720 AVC stream with 4-byte lengths, one SPS and one PPS.
    if(entry.word(24)!=(1280u<<16|720u))return false;
    auto cfg=entry.child("avcC",78);
    if(cfg.size<12||cfg.size>1024||cfg.p[0]!=1||(cfg.p[4]&3)!=3||(cfg.p[5]&31)!=1)return false;
    size_t at=6;
    for(int type:{7,8}){
        if(type==8&&(at>=cfg.size||cfg.p[at++]!=1))return false;
        if(at+2>=cfg.size)return false;
        const size_t n=cfg.p[at]*256+cfg.p[at+1];at+=2;
        if(!n||n>cfg.size-at||(cfg.p[at]&31)!=type)return false;
        headers.insert(headers.end(),{0,0,0,1});
        headers.insert(headers.end(),cfg.p+at,cfg.p+at+n);
        at+=n;
    }
    return true;
}

bool packets(Box table,const Cue& cue,Clip& clip){
    auto sizes=table.child("stsz"),timing=table.child("stts"),sync=table.child("stss");
    auto order=table.child("ctts"),mapping=table.child("stsc"),offsets=table.child("stco");
    unsigned stride=4;
    if(!offsets.size){offsets=table.child("co64");stride=8;}
    const unsigned samples=sizes.word(8);
    if(samples>10000||samples<unsigned(cue.first+cue.span+1)||sizes.word(4)||sizes.size!=12+4*samples||
       timing.count(8)!=1||timing.word(8)!=samples||timing.word(12)!=1001||
       !sync.count(4)||!order.count(8)||!mapping.count(12)||!offsets.count(stride)||
       mapping.word(8)!=1||!avc(table.child("stsd"),clip.headers))return false;
    // Seek back to the closest sync sample. Decode a few frames past the
    // last displayed picture for B-frame reordering. Never read the rest.
    unsigned begin=samples;
    for(unsigned i=0;i<sync.count(4);i++){
        const unsigned s=sync.word(8+4*i);
        if(!s||s>samples)return false;
        if(s-1>unsigned(cue.first))break;
        begin=s-1;
    }
    const unsigned end=std::min(samples,unsigned(cue.first+cue.span)+9);
    if(begin>unsigned(cue.first)||end-begin>180)return false;
    unsigned seq=0,run=0,repeats=0,delay=0,sample=0;
    for(unsigned c=1;c<=offsets.count(stride)&&sample<end;c++){
        if(seq+1<mapping.count(12)&&mapping.word(20+12*seq)==c)++seq;
        unsigned n=mapping.word(12+12*seq);
        const unsigned i=8+(c-1)*stride;
        if(!n||n>5||mapping.word(16+seq*12)!=1||(stride==8&&offsets.word(i)))return false;
        unsigned pos=offsets.word(i+stride-4);
        for(unsigned j=0;j<n&&sample<end;j++,sample++){
            unsigned size=sizes.word(12+4*sample);
            if(size<5||size>1024*1024||size>cue.length||pos>cue.length-size)return false;
            if(!repeats){
                if(run>=order.count(8))return false;
                repeats=order.word(8+8*run);delay=order.word(12+8*run++);
                if(!repeats||repeats>samples||delay%1001||delay>8*1001)return false;
            }
            --repeats;
            if(sample>=begin){
                int pts=int(sample+delay/1001)-1;
                if(!clip.packets.empty()){
                    const auto& last=clip.packets.back();
                    if(pos<last.offset+last.size)return false;
                }
                clip.packets.push_back({pos,size,pts});
            }
            pos+=size;
        }
    }
    return sample==end&&!clip.packets.empty();
}
} // namespace

bool demux(const EdenDsmodHostApi& host,int game,int scene,Clip& out){
    if(!host.read_romfs||unsigned(game)>1||unsigned(scene)>=scenes)return false;
    const auto& cue=cues[game][scene];
    if(host.read_romfs(host.userdata,cue.path,0,nullptr,0)!=cue.length)return false;
    auto read=[&](unsigned at,void* dst,unsigned n){
        return at<=cue.length&&n<=cue.length-at&&
               host.read_romfs(host.userdata,cue.path,at,dst,n)==n;
    };
    // Some files put the index after mdat, some ahead of it.
    uint8_t header[8];
    for(unsigned i=0,at=0;i<8;i++){
        if(!read(at,header,8))return false;
        const unsigned size=Box{header,8}.word(0);
        if(size<8||size>cue.length-at)return false;
        if(std::memcmp(header+4,"moov",4)){at+=size;continue;}
        if(size>256*1024)return false;
        Bytes info(size-8);
        if(!read(at+8,info.data(),unsigned(info.size())))return false;
        Box track=Box{info.data(),info.size()}.child("trak").child("mdia");
        if(track.child("mdhd").word(12)!=30000||
           track.child("hdlr").word(8)!=0x76696465)return false; // vide
        Clip clip;
        if(!packets(track.child("minf").child("stbl"),cue,clip))return false;
        clip.first=cue.first;clip.center=cue.center;clip.span=cue.span;
        const unsigned start=clip.packets.front().offset;
        const auto& last=clip.packets.back();
        const unsigned length=last.offset+last.size-start;
        if(length>8*1024*1024)return false;
        clip.payload.resize(length);
        // Bound each request. Only video packets are ever sent to a decoder.
        for(unsigned n=0;n<length;){
            unsigned take=std::min(length-n,256u*1024);
            if(!read(start+n,clip.payload.data()+n,take))return false;
            n+=take;
        }
        for(auto& packet:clip.packets){
            packet.offset-=start;
            Box sample{clip.payload.data()+packet.offset,packet.size};
            for(unsigned k=0;k<packet.size;){
                const unsigned bytes=sample.word(k);
                if(!bytes||bytes>packet.size-k-4)return false;
                auto* p=clip.payload.data()+packet.offset+k;
                p[0]=p[1]=p[2]=0;p[3]=1; // Annex B
                k+=4+bytes;
            }
        }
        out=std::move(clip);
        return true;
    }
    return false;
}

#if defined(__ANDROID__)
std::unique_ptr<Decoder> android_decoder();
#endif
const Photo* Movie::show(const EdenDsmodHostApi* host,int game,int scene,int frame,int channel){
    if(!host||!host->read_romfs||unsigned(game)>1||unsigned(scene)>=scenes||frame<0){
        playback=Playback::Missing;
        return nullptr;
    }
    if(selection!=game*scenes+scene||frame<previous){
        *this={};
        selection=game*scenes+scene;
#if defined(__ANDROID__)
        decoder=android_decoder();
#else
        if(factory)decoder=factory();
#endif
        if(decoder)decoder->channel=channel;
        if(!decoder||!demux(*host,game,scene,clip))decoder.reset();
        else length=clip.length();
    }
    if(length)frame=std::min(frame,length-1);
    if(frame==previous)return still?&still:nullptr;
    if(!decoder){playback=Playback::Missing;return nullptr;}
    if(!decoder->frame(clip,frame,still)){
        if(decoder->pending){
            playback=Playback::Waiting;
            return still?&still:nullptr;
        }
        playback=Playback::Missing;
        decoder.reset();clip={};still={};return nullptr;
    }
    playback=Playback::Showing;
    previous=frame;
    still.center=clip.center;
    if(frame==length-1){decoder.reset();clip={};}
    return &still;
}
} // namespace spira::icons
